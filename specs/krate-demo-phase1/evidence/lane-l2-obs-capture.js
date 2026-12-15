// Lane L2: OBS window capture (specs/krate-demo-phase1, task T047; plan §10 row L2, §3.6, §3.10; spec FR-008,
// FR-035, FR-050, FR-051, FR-054, FR-055, DS8; SC-022, SC-033, SC-034). A main-loop lane: no agent runs it without
// --dry-run.
//
//   node specs/krate-demo-phase1/evidence/lane-l2-obs-capture.js [--dry-run]
//
// Real run (plan §3.10's six steps):
//   1. prints the plan (never open the preset browser, plan §6);
//   2. the user confirms the run; ffmpeg and ffprobe must be installed first (the analysis needs them);
//   3. the FR-013 listings and the Krate module processes; then obsNotRunningCase with OBS closed (the user keeps it
//      closed until asked), then the user starts OBS and says whether it runs portable (DS8);
//   4. the spike in window mode, seeded (FR-046), through the probe driver's launchSpike; clock_sync x 50 and
//      clock.mjs calibrate (FR-008); the step file's steps up to its schedule (load, process_start, editor_open,
//      window_info, the "recorder ready" pause); one PrintWindow reference capture (plan §3.6); obsCapture, whose
//      `during` plays the schedule and the FR-055 pause; then the file's snapshot and stop steps;
//   5. the after listings;
//   6. the analysis (ffprobe count, duration and rate; the first-packet timestamp; video.mjs crop of the
//      MorphPosition slider rect mapped through GetSceneItemTransform, frames.mjs threshold and delays; the FR-054
//      budget terms; the identical share over the moving interval; contentShares; six PNG frames with the user's
//      answer each; the FR-055 answers), then the P1-05, P1-14, P1-17 and P1-18 records under
//      specs/krate-demo/probes/records/ and specs/krate-demo-phase1/evidence/records/l2.md.
// The spike's log, the WAV, the OBS file, the reference capture and the PNG frames are media under
// F:/tmp/krate-demo-probes/ (DS4); the records name each one's path, size and SHA-256.
//
// --dry-run imports every module the lane uses, validates and splits the step file (allowPause: true), reads the rect
// table, checks that the spike exe and the Profundum bundle exist, reports whether ffmpeg, ffprobe and the OBS password
// are present (not required in a dry run), prints the plan and exits 0 (1 if a needed path is missing or the step
// file does not have the expected shape). It spawns nothing, connects to nothing and writes nothing.
//
// The OBS password is never read or printed here: obs-client.mjs reads KRATE_DEMO_OBS_PASSWORD (DS8); this script only
// says whether the variable is set. The script prints no URL. CommonJS, Node built-ins only (FR-081).
'use strict';

const crypto = require('node:crypto');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const { pathToFileURL } = require('node:url');

const lane = require('./lane-common.js');

const { repoRoot } = lane;
const PROBES = path.join(repoRoot, 'apps', 'krate-demo', 'probes');
const MODULE_FILES = {
  driver: path.join(PROBES, 'driver', 'probe-driver.mjs'),
  launchEnv: path.join(PROBES, 'driver', 'launch-env.mjs'),
  obs: path.join(PROBES, 'capture', 'obs-probe.mjs'),
  video: path.join(PROBES, 'analysis', 'video.mjs'),
  frames: path.join(PROBES, 'analysis', 'frames.mjs'),
  clock: path.join(PROBES, 'analysis', 'clock.mjs'),
  png: path.join(PROBES, 'analysis', 'png.mjs'),
  image: path.join(PROBES, 'analysis', 'image.mjs'),
};
const STEPS_FILE = path.join(PROBES, 'host-spike', 'steps', 'l2-l3-change-series.json');
const RECTS_FILE = path.join(PROBES, 'host-spike', 'steps', 'rects-profundum.json');

const MEDIA = 'F:/tmp/krate-demo-probes';
const OBS_RECORD_DIR = `${MEDIA}/P1-14`; // obsCapture's SetRecordDirectory (plan §3.6 step 5)
const SPIKE_DIR = `${MEDIA}/L2/spike`; // spike-log.jsonl and spike-stderr.txt (the per-block log is over 1 MB, DS4)
const DRIVER_LOG = `${MEDIA}/L2/driver-log.jsonl`; // every call and reply, process_stats polls included (DS4)
const FRAMES_DIR = `${MEDIA}/P1-14/frames`;
const REFERENCE_BMP = `${MEDIA}/P1-14/reference.bmp`;
const REFERENCE_PNG = `${MEDIA}/P1-14/frames/reference.png`;

const RECORDS = 'specs/krate-demo/probes/records';
const LANE_RECORD = 'specs/krate-demo-phase1/evidence/records/l2.md';
const LISTINGS_RECORD = 'specs/krate-demo-phase1/evidence/records/l2-listings.json';
const RUN_RECORD = `${RECORDS}/P1-14/lane-run.json`;
const COMMAND = 'node specs/krate-demo-phase1/evidence/lane-l2-obs-capture.js';

const CLOCK_EXCHANGES = 50; // plan §3.7: 50 exchanges per calibration (FR-008: at least 20)
const MORPH_POSITION_ID = 105; // FR-035's parameter, from the step file's data; checked against it below
const SLIDER_CONTROL = 'MorphPosition slider';
const CANVAS = Object.freeze({ w: 1920, h: 1080 }); // obs-probe.mjs SetVideoSettings (plan §3.6 step 5, Q7)
const EXPECTED_FPS = 60;
const NO_CHANGE_SECONDS = 2; // FR-035: a no-change interval of at least 2 s, taken right before the first change

/**
 * The sample the FR-055 prompt waits for: 2 s after the last change of the series, so the user's option menu and
 * tooltip overlap none of the >= 20 changes SC-022's delay is taken over (the first run's interaction began after the
 * first change and change 6 was never detected, results.md P1-05). FR-055 asks only for "during the OBS run".
 */
function fr055TargetSample(plan, baseSample) {
  const c = plan.changes;
  return baseSample + (c.offset ?? 0) + (c.values.length - 1) * c.everySamples + NO_CHANGE_SECONDS * plan.sampleRate;
}
const SKIPPED_BAR = 0.001; // FR-083 Q12: at most 0.1 % of the frames skipped
const COUNT_BAR = 0.005; // FR-083 Q12: frame count within ±0.5 % of wall-clock length × 60
const SIX_POINTS = [0, 0.2, 0.4, 0.6, 0.8, 1]; // plan §3.6: frames at 0 % to 100 % of the file
const FRAME_ANSWERS = ['editor', 'black', 'lock screen', 'other'];
const SEED_REL = 'Krate Audio/Profundum/update_state.json';
// obs-websocket's sceneItemTransform `alignment` is a bit set (libobs OBS_ALIGN_LEFT 1, OBS_ALIGN_TOP 4); a new
// scene item is top-left aligned, 5. The rect mapping below handles only that case, unrotated and without bounds,
// and records "not mapped" with the reason otherwise (plan §1.2 lists the transform keys).
const ALIGN_TOP_LEFT = 5;

const importModule = (file) => import(pathToFileURL(file).href);

async function importAll() {
  const out = {};
  for (const [name, file] of Object.entries(MODULE_FILES)) out[name] = await importModule(file);
  return out;
}

// JSON with BigInt values written as decimal strings (nanosecond timestamps exceed 2^53).
const toJson = (value) => `${JSON.stringify(value, (_k, v) => (typeof v === 'bigint' ? String(v) : v), 2)}\n`;
const nsToMs = (ns) => Number(ns) / 1e6;

function median(values) {
  if (values.length === 0) return null;
  const s = [...values].sort((a, b) => a - b);
  const mid = Math.floor(s.length / 2);
  return s.length % 2 ? s[mid] : (s[mid - 1] + s[mid]) / 2;
}

function fileFacts(file) {
  if (!file || !fs.existsSync(file)) return { path: file ?? null, exists: false };
  const data = fs.readFileSync(file);
  return { path: file, exists: true, size: data.length, sha256: crypto.createHash('sha256').update(data).digest('hex') };
}

// ffmpeg or ffprobe: the folder in KRATE_DEMO_FFMPEG (video.mjs toolPath), else the first PATH match. null if absent.
function findTool(name, env = process.env) {
  const exe = process.platform === 'win32' ? `${name}.exe` : name;
  if (env.KRATE_DEMO_FFMPEG) {
    const p = path.join(env.KRATE_DEMO_FFMPEG, exe);
    return fs.existsSync(p) ? p : null;
  }
  for (const dir of (env.PATH || env.Path || '').split(path.delimiter)) {
    if (!dir) continue;
    const p = path.join(dir, exe);
    if (fs.existsSync(p) && fs.statSync(p).isFile()) return p;
  }
  return null;
}

// ---------------------------------------------------------------------------------------------------------------
// The step file, split around obsCapture: part A before the schedule, part B (obsCapture's `during`) from the
// schedule up to the snapshot, part C the snapshot and stop. Throws if the file does not have that shape.
// ---------------------------------------------------------------------------------------------------------------
function loadPlan(driver) {
  const stepsJson = JSON.parse(fs.readFileSync(STEPS_FILE, 'utf8'));
  driver.validateSteps(stepsJson, { allowPause: true });
  if (stepsJson.mode !== 'window') throw new Error('l2-l3-change-series.json: mode must be "window"');
  if (stepsJson.seedUpdateCheck !== true) throw new Error('l2-l3-change-series.json: seedUpdateCheck must be true (FR-046)');
  const steps = stepsJson.steps;
  const iSchedule = steps.findIndex((s) => s.schedule !== undefined);
  const iSnapshot = steps.findIndex((s) => s.snapshot !== undefined);
  const last = steps.length - 1;
  if (iSchedule < 0 || steps.filter((s) => s.schedule !== undefined).length !== 1) throw new Error('step file: needs exactly one schedule step');
  if (iSnapshot !== last - 1 || steps[last].call !== 'stop') throw new Error('step file: must end with a snapshot step, then stop (PD16)');
  if (iSnapshot < iSchedule) throw new Error('step file: the snapshot must come after the schedule');
  const head = steps.slice(0, iSchedule);
  const load = head.find((s) => s.call === 'load');
  if (!load) throw new Error('step file: no load step before the schedule');
  if (!head.some((s) => s.call === 'process_start')) throw new Error('step file: no process_start before the schedule');
  if (!head.some((s) => s.call === 'editor_open')) throw new Error('step file: no editor_open before the schedule');
  const windowStep = head.find((s) => s.call === 'window_info' && typeof s.saveAs === 'string');
  if (!windowStep) throw new Error('step file: no window_info step with saveAs before the schedule');
  const fr055 = steps.slice(iSchedule + 1, iSnapshot).find((s) => s.pause !== undefined);
  if (!fr055) throw new Error('step file: no pause (the FR-055 prompt) between the schedule and the snapshot');
  const sched = steps[iSchedule].schedule;
  const changes = [sched.changes].flat().filter((c) => c !== undefined);
  if (changes.length !== 1 || changes[0].id !== MORPH_POSITION_ID || changes[0].values.length < 20) {
    throw new Error(`step file: the schedule needs one changes series of parameter ${MORPH_POSITION_ID} with at least 20 values (FR-035)`);
  }
  const blockSize = load.params?.blockSize;
  const sampleRate = load.params?.sampleRate;
  if (!Number.isInteger(blockSize) || !Number.isInteger(sampleRate)) throw new Error('step file: load needs sampleRate and blockSize');
  const firstChangeOffset = changes[0].offset ?? 0;
  if (firstChangeOffset < NO_CHANGE_SECONDS * sampleRate) {
    throw new Error(`step file: the first change is at offset ${firstChangeOffset}, leaving no ${NO_CHANGE_SECONDS} s no-change interval (FR-035)`);
  }
  const part = (from, to) => ({ ...stepsJson, steps: steps.slice(from, to) });
  return {
    stepsJson,
    partA: part(0, iSchedule),
    partB: part(iSchedule, iSnapshot),
    partC: part(iSnapshot, steps.length),
    offsets: { A: 0, B: iSchedule, C: iSnapshot },
    windowVar: windowStep.saveAs,
    editorVar: head.find((s) => s.call === 'editor_open').saveAs ?? null,
    fr055Text: fr055.pause,
    changes: changes[0],
    blockSize,
    sampleRate,
    wavPath: head.find((s) => s.call === 'process_start').params?.wavPath ?? null,
  };
}

function loadSliderRect() {
  const table = JSON.parse(fs.readFileSync(RECTS_FILE, 'utf8'));
  const control = table.controls.find((c) => c.control === SLIDER_CONTROL);
  if (!control || control.id !== MORPH_POSITION_ID) throw new Error(`rects-profundum.json: no "${SLIDER_CONTROL}" row for parameter ${MORPH_POSITION_ID}`);
  return { rect: control.rect, clientSize: table.clientSize, zoom: table.zoom, scale: table.scale, source: control.uidescLine };
}

// ---------------------------------------------------------------------------------------------------------------
// Rect mapping (FR-035): a client-area rect into the video, through the scene item's transform.
// ---------------------------------------------------------------------------------------------------------------
function mapRect(rect, transform, video) {
  if (!transform) return { mapped: null, reason: 'no sceneItemTransform recorded' };
  const t = transform;
  if (t.rotation !== 0) return { mapped: null, reason: `rotation ${t.rotation} is not mapped` };
  if (t.alignment !== ALIGN_TOP_LEFT) return { mapped: null, reason: `alignment ${t.alignment} is not mapped (only ${ALIGN_TOP_LEFT}, top-left)` };
  if (t.boundsType !== 'OBS_BOUNDS_NONE') return { mapped: null, reason: `boundsType ${t.boundsType} is not mapped` };
  const sx = t.scaleX * (video.w / CANVAS.w);
  const sy = t.scaleY * (video.h / CANVAS.h);
  const ox = t.positionX * (video.w / CANVAS.w);
  const oy = t.positionY * (video.h / CANVAS.h);
  const x0 = ox + (rect.x - (t.cropLeft ?? 0)) * sx;
  const y0 = oy + (rect.y - (t.cropTop ?? 0)) * sy;
  const mapped = { x: Math.round(x0), y: Math.round(y0), w: Math.round(rect.w * sx), h: Math.round(rect.h * sy) };
  const arithmetic = `x = positionX ${t.positionX} x ${video.w}/${CANVAS.w} + (rect.x ${rect.x} - cropLeft ${t.cropLeft ?? 0}) `
    + `x scaleX ${t.scaleX} x ${video.w}/${CANVAS.w} = ${x0}; y = positionY ${t.positionY} x ${video.h}/${CANVAS.h} + `
    + `(rect.y ${rect.y} - cropTop ${t.cropTop ?? 0}) x scaleY ${t.scaleY} x ${video.h}/${CANVAS.h} = ${y0}; `
    + `w = ${rect.w} x ${sx} ; h = ${rect.h} x ${sy}; rounded ${JSON.stringify(mapped)}`;
  if (mapped.x < 0 || mapped.y < 0 || mapped.w <= 0 || mapped.h <= 0 || mapped.x + mapped.w > video.w || mapped.y + mapped.h > video.h) {
    return { mapped: null, reason: `mapped rect ${JSON.stringify(mapped)} lies outside the ${video.w} x ${video.h} video`, arithmetic };
  }
  return { mapped, reason: null, arithmetic };
}

// ---------------------------------------------------------------------------------------------------------------
// The spike log's `applied` lines of the change series, each with its time on the spike's clock (FR-008).
// ---------------------------------------------------------------------------------------------------------------
function changeTimes(logPath, uploaded, { blockSize, sampleRate }) {
  const entries = uploaded?.entries ?? [];
  const out = [];
  for (const line of fs.readFileSync(logPath, 'utf8').split('\n')) {
    if (!line.includes('"applied"')) continue;
    let rec;
    try {
      rec = JSON.parse(line);
    } catch {
      continue;
    }
    if (rec.event !== 'applied') continue;
    const entry = entries[rec.entryIndex];
    if (!entry || entry.op !== 'param' || entry.id !== MORPH_POSITION_ID) continue;
    // The block's start time plus the entry's offset inside the block, at the block's audio rate.
    const inBlock = rec.appliedSample - rec.block * blockSize;
    const spikeNs = BigInt(rec.startNs) + BigInt(Math.round((inBlock * 1e9) / sampleRate));
    out.push({
      entryIndex: rec.entryIndex,
      value: entry.value,
      scheduledSample: rec.scheduledSample,
      appliedSample: rec.appliedSample,
      block: rec.block,
      blockStartNs: rec.startNs,
      spikeNs,
    });
  }
  return out.sort((a, b) => a.appliedSample - b.appliedSample);
}

// ---------------------------------------------------------------------------------------------------------------
// Video analysis: two decodes, one of the slider rect (rgb24, FR-035) and one of the whole frame (gray: identical
// share, contentShares, the six frames).
// ---------------------------------------------------------------------------------------------------------------
async function probeFile(m, file) {
  const count = await m.video.ffprobeJson(m.video.countFramesArgs(file));
  const first = await m.video.ffprobeJson(m.video.firstPacketArgs(file));
  // ffprobe -show_entries SECTION=ENTRY[,...][:SECTION=...] (ffprobe documentation, "-show_entries").
  const size = await m.video.ffprobeJson(['-v', 'error', '-select_streams', 'v:0',
    '-show_entries', 'stream=width,height:format=duration', '-of', 'json', file]);
  const stream = count.streams?.[0] ?? {};
  const [num, den] = String(stream.avg_frame_rate ?? '0/1').split('/').map(Number);
  return {
    nbReadFrames: Number(stream.nb_read_frames),
    avgFrameRate: stream.avg_frame_rate ?? null,
    fps: den ? num / den : null,
    streamDuration: stream.duration ?? null,
    formatDuration: size.format?.duration ?? null,
    width: size.streams?.[0]?.width ?? null,
    height: size.streams?.[0]?.height ?? null,
    formatStartTime: first.format?.start_time ?? null,
    firstPacketPtsTime: first.packets?.[0]?.pts_time ?? null,
  };
}

async function rectDiffs(m, file, rect) {
  const diffs = [];
  let prev = null;
  await m.video.decodeFrames(file, { rect, pixFmt: 'rgb24' }, ({ data }) => {
    diffs.push(prev ? m.frames.frameDiff(prev, data) : null);
    prev = data;
  });
  return diffs;
}

async function wholeFramePass(m, file, { w, h, clientRect, sixIndices }) {
  const diffs = [];
  const whole = { frames: 0, black: 0, uniform: 0 };
  const client = clientRect ? { frames: 0, black: 0, uniform: 0 } : null;
  const kept = new Map();
  let prev = null;
  await m.video.decodeFrames(file, { pixFmt: 'gray', w, h }, (frame) => {
    diffs.push(prev ? m.frames.frameDiff(prev, frame.data) : null);
    prev = frame.data;
    const c = m.frames.classifyFrame(frame);
    whole.frames++;
    if (c.black) whole.black++;
    if (c.uniform) whole.uniform++;
    if (client) {
      const cc = m.frames.classifyFrame(frame, { rect: clientRect });
      client.frames++;
      if (cc.black) client.black++;
      if (cc.uniform) client.uniform++;
    }
    if (sixIndices.includes(frame.index)) kept.set(frame.index, frame.data);
  });
  return { diffs, whole, client, kept };
}

function grayToRgba(gray) {
  const rgba = new Uint8Array(gray.length * 4);
  for (let i = 0; i < gray.length; i++) {
    rgba[i * 4] = gray[i];
    rgba[i * 4 + 1] = gray[i];
    rgba[i * 4 + 2] = gray[i];
    rgba[i * 4 + 3] = 255;
  }
  return rgba;
}

// Frame interval [from, to) for video times [fromNs, toNs) relative to the origin, at `fps`.
const frameAt = (videoNs, fps) => Math.floor((Number(videoNs) / 1e9) * fps);

async function analyse(m, ctx) {
  const { file, obs, calibration, changes, plan, slider, interaction } = ctx;
  const out = { file: fileFacts(file) };
  const info = await probeFile(m, file);
  out.ffprobe = info;
  const fps = info.fps;
  if (!(fps > 0) || !(info.width > 0) || !(info.height > 0)) {
    out.error = 'ffprobe gave no frame rate or size';
    return out;
  }
  const video = { w: info.width, h: info.height };
  const tActive = BigInt(obs.t_active);
  const tSend = BigInt(obs.t_send);
  const offsetNs = calibration.offsetNs; // spike minus Node (clock.mjs)
  // A spike time on the video's timeline: into Node's clock, minus the origin (FR-054: RecordStateChanged active).
  const videoNsOf = (spikeNs) => spikeNs - offsetNs - tActive;

  // FR-050 item 6 and FR-051 "the file".
  const wallNs = obs.stopEvent ? BigInt(obs.stopEvent.t) - tActive : null;
  out.wallClock = {
    from: 'RecordStateChanged outputActive:true (t_active)',
    to: obs.stopEvent ? 'RecordStateChanged outputActive:false' : 'not recorded (no stop event)',
    seconds: wallNs === null ? null : Number(wallNs) / 1e9,
    clock: 'Node process.hrtime.bigint() (FR-008)',
  };
  out.frameStats = wallNs === null ? null : m.frames.frameStats(info.nbReadFrames, Number(wallNs) / 1e9, EXPECTED_FPS);
  if (out.frameStats) out.frameStats.withinBar = Math.abs(out.frameStats.deviationPercent) <= COUNT_BAR * 100;

  // The mapped rects.
  const sliderMap = mapRect(slider.rect, obs.transform, video);
  const clientMap = mapRect({ x: 0, y: 0, w: slider.clientSize.w, h: slider.clientSize.h }, obs.transform, video);
  out.mapping = {
    transform: obs.transform,
    sourceSize: obs.transform ? { w: obs.transform.sourceWidth, h: obs.transform.sourceHeight } : null,
    expectedClientSize: { w: slider.clientSize.w, h: slider.clientSize.h },
    sliderClientRect: slider.rect,
    slider: sliderMap,
    client: clientMap,
  };

  // Frames of the change series on the video timeline.
  const series = changes.map((c) => ({ ...c, videoNs: videoNsOf(c.spikeNs) }));
  const firstChangeNs = series.length ? series[0].videoNs : null;
  const lastChangeNs = series.length ? series[series.length - 1].videoNs : null;
  const noChange = firstChangeNs === null ? null : {
    fromFrame: Math.max(1, frameAt(firstChangeNs - BigInt(NO_CHANGE_SECONDS * 1e9), fps)),
    toFrame: frameAt(firstChangeNs, fps), // exclusive
  };
  if (noChange) {
    noChange.seconds = (noChange.toFrame - noChange.fromFrame) / fps;
    noChange.note = `the ${NO_CHANGE_SECONDS} s before the first MorphPosition change (note held, no parameter change)`;
  }
  const moving = firstChangeNs === null ? null : {
    fromFrame: Math.max(1, frameAt(firstChangeNs, fps)),
    toFrame: Math.min(info.nbReadFrames, frameAt(lastChangeNs, fps) + Math.round(2 * fps)),
  };
  if (moving) moving.seconds = (moving.toFrame - moving.fromFrame) / fps;

  // Six frame indices (plan §3.6).
  const sixIndices = SIX_POINTS.map((p) => Math.round(p * (info.nbReadFrames - 1)));

  // FR-035: the slider rect's diffs, the threshold over the no-change interval, and per-change delays.
  if (sliderMap.mapped && noChange && noChange.toFrame > noChange.fromFrame) {
    const diffs = await rectDiffs(m, file, sliderMap.mapped);
    const threshold = m.frames.calibrateThreshold(diffs.slice(noChange.fromFrame, noChange.toFrame));
    const rows = series.map((c, i) => {
      const from = Math.max(1, frameAt(c.videoNs, fps));
      const to = i + 1 < series.length ? frameAt(series[i + 1].videoNs, fps) : diffs.length;
      const hit = m.frames.firstChangedFrame(diffs.slice(0, to), from, threshold);
      const delayMs = hit === null ? null : (hit / fps) * 1000 - Number(c.videoNs) / 1e6;
      const windowEndNs = i + 1 < series.length ? series[i + 1].videoNs : BigInt(Math.round((diffs.length / fps) * 1e9));
      const overlapsInteraction = interaction !== null
        && c.videoNs < interaction.toVideoNs && windowEndNs > interaction.fromVideoNs;
      return {
        entryIndex: c.entryIndex,
        value: c.value,
        scheduledSample: c.scheduledSample,
        appliedSample: c.appliedSample,
        spikeNs: c.spikeNs,
        changeVideoMs: Number(c.videoNs) / 1e6,
        searchFrames: [from, to],
        firstChangedFrame: hit,
        delayMs,
        overlapsFr055Interaction: overlapsInteraction,
      };
    });
    const found = rows.filter((r) => r.delayMs !== null).map((r) => r.delayMs);
    out.fr035 = {
      threshold,
      thresholdRule: '3 x p99 of the slider-rect frame diffs over the no-change interval (frames.mjs calibrateThreshold)',
      noChangeInterval: noChange,
      changes: rows,
      delay: {
        count: found.length,
        of: rows.length,
        medianMs: median(found),
        maxMs: found.length ? Math.max(...found) : null,
        includesOriginError: true, // FR-054: the origin error and the delay are confounded in this method
      },
    };
  } else {
    out.fr035 = { skipped: sliderMap.reason ?? 'no change series or no no-change interval in the file' };
  }

  // FR-054 budget terms (FR-035 reports against the same budget).
  const framePeriodMs = 1000 / fps;
  const originErrorBoundMs = nsToMs(tActive - tSend);
  const calibrationBoundMs = nsToMs(calibration.boundNs);
  out.budget = {
    framePeriodMs,
    originErrorBoundMs,
    originErrorAssumption: 'the first frame is captured between sending StartRecord and the outputActive event (FR-054)',
    calibrationBoundMs,
    totalMs: framePeriodMs + originErrorBoundMs + calibrationBoundMs,
    plusMinusOneFrame: originErrorBoundMs + calibrationBoundMs < framePeriodMs,
  };

  // FR-054 A/V offset: the WAV's sample 0 on the video timeline, from each change's logged time and sample.
  const offsets = series.map((c) => {
    const wavZeroSpikeNs = c.spikeNs - BigInt(Math.round((c.appliedSample * 1e9) / plan.sampleRate));
    return nsToMs(videoNsOf(wavZeroSpikeNs));
  });
  const frameBased = (out.fr035.changes ?? [])
    .filter((r) => r.firstChangedFrame !== null)
    .map((r) => (r.firstChangedFrame / fps) * 1000 - (r.appliedSample / plan.sampleRate) * 1000);
  out.avOffset = {
    definition: 'video time minus WAV time of the same instant, in ms (negative: the WAV started before the video)',
    method: 'each change: the audio thread\'s block start time (spike steady_clock) at the change\'s applied sample, '
      + 'minus the sample\'s audio time, into Node\'s clock by the clock_sync offset, minus the recording origin '
      + '(t_active, Node hrtime)',
    perChangeMs: offsets,
    medianMs: median(offsets),
    spreadMs: offsets.length ? Math.max(...offsets) - Math.min(...offsets) : null,
    frameBased: {
      definition: 'first frame showing the change (FR-035 detector) minus the change\'s WAV time = offset + delay',
      perChangeMs: frameBased,
      medianMs: median(frameBased),
    },
    budget: out.budget,
  };

  // Whole frames: identical share over the moving interval (FR-083 Q12), contentShares, six frames.
  const clientRect = clientMap.mapped;
  const pass = await wholeFramePass(m, file, { w: video.w, h: video.h, clientRect, sixIndices });
  out.contentShares = { whole: pass.whole, mappedClientRect: pass.client, rule: 'black: >= 99 % of pixels luma <= 16; uniform: max - min luma <= 8 (frames.mjs)' };
  if (noChange && moving && noChange.toFrame > noChange.fromFrame && moving.toFrame > moving.fromFrame) {
    const wholeThreshold = m.frames.calibrateThreshold(pass.diffs.slice(noChange.fromFrame, noChange.toFrame));
    out.identical = {
      interval: moving,
      threshold: wholeThreshold,
      thresholdRule: '3 x p99 of whole-frame gray diffs over the same no-change interval',
      share: m.frames.identicalShare(pass.diffs.slice(moving.fromFrame, moving.toFrame), wholeThreshold),
    };
  } else {
    out.identical = { skipped: 'no moving or no-change interval' };
  }
  fs.mkdirSync(FRAMES_DIR, { recursive: true });
  out.sixFrames = sixIndices.map((index, k) => {
    const data = pass.kept.get(index);
    const file6 = `${FRAMES_DIR}/frame-${String(Math.round(SIX_POINTS[k] * 100)).padStart(3, '0')}pct.png`;
    if (data) fs.writeFileSync(file6, m.png.encodePng(grayToRgba(data), video.w, video.h));
    return { at: `${Math.round(SIX_POINTS[k] * 100)} %`, index, gray: true, ...fileFacts(data ? file6 : null) };
  });
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Questions to the user.
// ---------------------------------------------------------------------------------------------------------------
async function askChoice(question, choices) {
  for (let attempt = 0; attempt < 3; attempt++) {
    const answer = String(await lane.ask(`${question} [${choices.join(' / ')}] `)).trim().toLowerCase();
    if (choices.includes(answer)) return answer;
    if (answer === '') break;
    console.log(`Please answer one of: ${choices.join(', ')}.`);
  }
  return 'no answer';
}

// ---------------------------------------------------------------------------------------------------------------
// Records.
// ---------------------------------------------------------------------------------------------------------------
function toolVersion(exe) {
  if (!exe) return null;
  const r = spawnSync(exe, ['-version'], { encoding: 'utf8', windowsHide: true });
  return r.status === 0 ? r.stdout.split('\n')[0].trim() : `unavailable (exit ${r.status})`;
}

// FR-006 through lane-common's envRecord (module binary with size, mtime and SHA-256; the spike exe with its size),
// plus this lane's tools.
function envRecord({ plan, loadResult, spike, tools, obsVersions }) {
  const env = lane.envRecord({
    modulePath: path.join(repoRoot, plan.stepsJson.module),
    classInfo: { cid: loadResult?.classInfo?.cid ?? plan.stepsJson.uid, version: loadResult?.classInfo?.version ?? null },
    spike,
  });
  return {
    ...env,
    windowsBuild: { ...env.windowsBuild, osVersion: os.version() },
    tools: { ...env.tools, ffmpeg: tools.ffmpegVersion, ffprobe: tools.ffprobeVersion, obs: obsVersions },
  };
}

function writeP1(id, result, env) {
  lane.writeRecord(`${RECORDS}/${id}/result.json`, toJson(result));
  lane.writeRecord(`${RECORDS}/${id}/command.txt`, `${COMMAND}\n`);
  lane.writeRecord(`${RECORDS}/${id}/env.json`, toJson(env));
}

function fr050Items(obs, analysis, sixAnswers) {
  const v = obs.probeSettings?.videoSettings;
  const ff = analysis?.ffprobe;
  const captured = (obs.captureAttempts ?? []).some((a) => a.ok);
  const allEditor = sixAnswers.length === SIX_POINTS.length && sixAnswers.every((a) => a.answer === 'editor');
  const verdict = (ok) => (ok ? 'pass' : 'fail');
  return {
    item1: {
      verdict: verdict(obs.windowKind === 'window_capture' && captured && allEditor),
      rule: 'window_capture discovered with GetInputKindList, a capture attempt reported a source size, and the user answered "editor" for all six frames',
      windowKind: obs.windowKind,
      captureMethod: obs.captureMethod,
      captureAttempts: obs.captureAttempts,
    },
    item2: {
      assessment: 'The spike renders to a WAV file with no audio device (D4, FR-022, FR-024), so OBS has no audio of the '
        + 'spike to capture; an OBS audio route would need the host to play to a device or a virtual cable (FR-025, P1-09).',
    },
    item3: {
      verdict: verdict(obs.isolation?.profileCheck !== null && obs.settingRefusals?.length === 0 && obs.sceneItemId !== null
        && v?.baseWidth === CANVAS.w && v?.baseHeight === CANVAS.h && v?.fpsNumerator === EXPECTED_FPS && v?.fpsDenominator === 1),
      rule: 'probe profile current, no setting refused, input created, GetVideoSettings in the probe profile 1920 x 1080 at 60/1',
      probeSettings: obs.probeSettings,
    },
    item4: {
      verdict: verdict(obs.t_active !== null && obs.outputPath !== null),
      rule: 'StartRecord reached outputActive and StopRecord returned outputPath',
      outputPath: obs.outputPath,
    },
    item5: {
      verdict: verdict(obs.recordEvents?.some((e) => e.outputActive) && obs.stopEvent !== null && obs.recordStatus !== null),
      rule: 'RecordStateChanged seen active and inactive, GetRecordStatus answered; request errors are listed with code and comment',
      recordEvents: obs.recordEvents,
      recordStatus: obs.recordStatus,
      errors: obs.errors,
    },
    item6: {
      verdict: verdict(ff?.width === CANVAS.w && ff?.height === CANVAS.h && ff?.avgFrameRate === `${EXPECTED_FPS}/1`),
      rule: 'ffprobe of the file: 1920 x 1080, avg_frame_rate 60/1',
      ffprobe: ff ?? null,
    },
  };
}

function skippedShares(obs) {
  const a = obs.statsStart;
  const b = obs.statsStop;
  if (!a || !b) return null;
  const share = (skip, total) => {
    const ds = b[skip] - a[skip];
    const dt = b[total] - a[total];
    return { skipped: ds, total: dt, share: dt > 0 ? ds / dt : null };
  };
  const render = share('renderSkippedFrames', 'renderTotalFrames');
  const output = share('outputSkippedFrames', 'outputTotalFrames');
  return {
    render,
    output,
    bar: SKIPPED_BAR,
    withinBar: render.share !== null && output.share !== null && render.share <= SKIPPED_BAR && output.share <= SKIPPED_BAR,
  };
}

// ---------------------------------------------------------------------------------------------------------------
// Dry run.
// ---------------------------------------------------------------------------------------------------------------
function printPlan(plan) {
  console.log('Lane L2: OBS window capture (about 4 min; SC-022, SC-033, SC-034).');
  console.log('Never open the preset browser in this lane (plan §6). Keep OBS closed until the lane asks you to start it.');
  console.log('1. Confirm the run; ffmpeg and ffprobe must be installed (KRATE_DEMO_FFMPEG or PATH).');
  console.log('2. FR-013 listings and Krate module processes; then the "OBS not running" case (connect must fail in 5 s).');
  console.log('3. You start OBS (websocket server on port 4455, KRATE_DEMO_OBS_PASSWORD set in this shell) and say whether it runs portable.');
  console.log(`4. The spike in window mode, seeded, with ${path.relative(repoRoot, STEPS_FILE)}; clock_sync x ${CLOCK_EXCHANGES}; `
    + `${plan ? plan.partA.steps.length : '?'} steps up to the schedule; one reference capture; obsCapture (profile and `
    + 'collection "krate-demo-probe") with the change series and the FR-055 prompt inside the recording; snapshot; stop.');
  console.log('   After the last change of the series the lane asks you to open one parameter option menu (never the preset');
  console.log('   browser) and to hover one control until its tooltip shows.');
  console.log('5. After listings. 6. Analysis (ffprobe, video.mjs, frames.mjs, clock.mjs), six frames for your answer, the');
  console.log('   FR-055 questions, then the P1-05, P1-14, P1-17, P1-18 records and evidence/records/l2.md.');
  console.log(`Media: ${MEDIA}/P1-14 (OBS file, frames, reference), ${SPIKE_DIR} (spike log), the WAV of the step file.`);
}

async function dryRun() {
  let failed = 0;
  let plan = null;
  const m = await importAll();
  console.log(`Dry run: modules imported (lane-common.js, ${Object.keys(MODULE_FILES).map((k) => path.basename(MODULE_FILES[k])).join(', ')}).`);
  try {
    plan = loadPlan(m.driver);
    console.log(`- step file valid (allowPause: true) and split: ${plan.partA.steps.length} steps before the schedule, `
      + `${plan.partB.steps.length} inside the recording, ${plan.partC.steps.length} after; ${plan.changes.values.length} `
      + `changes of parameter ${plan.changes.id} every ${plan.changes.everySamples} samples`);
  } catch (err) {
    failed++;
    console.log(`- step file: ${err.message}  <- the lane needs it`);
  }
  try {
    const slider = loadSliderRect();
    console.log(`- rect table: ${SLIDER_CONTROL} ${JSON.stringify(slider.rect)} in a ${slider.clientSize.w} x ${slider.clientSize.h} client area`);
  } catch (err) {
    failed++;
    console.log(`- rect table: ${err.message}  <- the lane needs it`);
  }
  const bundle = plan ? path.join(repoRoot, plan.stepsJson.module) : null;
  const need = [
    { what: 'host spike', file: lane.spikeExe() },
    { what: 'Profundum bundle', file: bundle },
  ];
  for (const n of need) {
    const ok = n.file !== null && fs.existsSync(n.file);
    if (!ok) failed++;
    console.log(`- ${n.what}: ${ok ? 'present' : 'absent'} (${n.file ?? 'unknown'})${ok ? '' : '  <- the lane needs it'}`);
  }
  for (const tool of ['ffmpeg', 'ffprobe']) {
    const found = findTool(tool);
    console.log(`- ${tool}: ${found ? `found (${found})` : 'not found (needed by the real run, not by a dry run)'}`);
  }
  console.log(`- KRATE_DEMO_OBS_PASSWORD: ${process.env.KRATE_DEMO_OBS_PASSWORD ? 'set' : 'not set'} (the value is never printed)`);
  printPlan(plan);
  console.log('Dry run: nothing spawned, nothing connected, nothing written.');
  return failed ? 1 : 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Real run.
// ---------------------------------------------------------------------------------------------------------------
async function realRun() {
  const m = await importAll();
  const plan = loadPlan(m.driver);
  const slider = loadSliderRect();
  printPlan(plan);

  const ffmpegExe = findTool('ffmpeg');
  const ffprobeExe = findTool('ffprobe');
  if (!ffmpegExe || !ffprobeExe) {
    console.log('ffmpeg and ffprobe are needed for the analysis: install FFmpeg on PATH or set KRATE_DEMO_FFMPEG first. Nothing ran.');
    return 1;
  }
  const tools = { ffmpegVersion: toolVersion(ffmpegExe), ffprobeVersion: toolVersion(ffprobeExe) };
  const spike = lane.spikeExe();
  for (const f of [spike, path.join(repoRoot, plan.stepsJson.module)]) {
    if (!fs.existsSync(f)) {
      console.log(`Missing: ${f}. Nothing ran.`);
      return 1;
    }
  }

  await lane.confirmOrExit('Run lane L2 now (a real-window recording on the desktop, about 4 min)?');
  const confirmedAt = new Date().toISOString();
  const passwordSet = Boolean(process.env.KRATE_DEMO_OBS_PASSWORD);

  const before = await lane.listingsBefore();
  const run = { confirmedAt, passwordSet, steps: [], errors: [] };

  // The "OBS not running" case first (FR-050 edge case).
  await lane.confirmOrExit('Is OBS closed right now (the lane first checks that a connect fails)?');
  run.notRunningCase = await m.obs.obsNotRunningCase();
  console.log(`OBS not running case: ${run.notRunningCase.pass ? 'pass' : 'fail'} (${run.notRunningCase.elapsedMs.toFixed(0)} ms)`);
  await lane.confirmOrExit('Start OBS now (websocket server on port 4455). Is it running?');
  run.portable = await askChoice('Does this OBS run portable (--portable, its own config folder, DS8)?', ['yes', 'no']);

  fs.mkdirSync(SPIKE_DIR, { recursive: true });
  if (plan.wavPath) fs.mkdirSync(path.dirname(plan.wavPath), { recursive: true });
  fs.mkdirSync(OBS_RECORD_DIR, { recursive: true });

  const prompt = (text) => lane.ask(`${text} `);
  const vars = {};
  const driverLog = fs.createWriteStream(DRIVER_LOG);
  const log = (entry) => driverLog.write(`${JSON.stringify({ t: process.hrtime.bigint(), ...entry },
    (_k, v) => (typeof v === 'bigint' ? String(v) : v))}\n`);
  let spawned = null;
  let exitInfo = null;
  let interaction = null;
  let obs = null;

  const runPart = async (part, offset) => {
    const { records } = await m.driver.runSteps(part, {
      client: spawned.client,
      prompt: partPrompt,
      vars,
      log,
      modulePath: spawned.launch.modulePath,
      appData: spawned.launch.appData,
    });
    for (const r of records) run.steps.push({ ...r, index: r.index + offset });
  };
  // The FR-055 pause: shown only 2 s after the last change of the series (fr055TargetSample), with the guidance the
  // analysis needs; its start and end times locate the interaction in the video.
  const partPrompt = async (text) => {
    if (text !== plan.fr055Text) return prompt(text);
    const target = fr055TargetSample(plan, vars.schedule.baseSample);
    for (;;) {
      const stats = await spawned.client.call('process_stats', {});
      if (stats.currentSample >= target) break;
      await new Promise((resolve) => setTimeout(resolve, 100));
    }
    console.log('FR-055: open one parameter option menu (never the preset browser), close it with Esc, then hover one');
    console.log('control until its tooltip shows, then move the pointer off the editor.');
    const fromNs = process.hrtime.bigint();
    const answer = await prompt(text);
    interaction = { fromNs, toNs: process.hrtime.bigint() };
    return answer;
  };

  try {
    spawned = await m.driver.launchSpike({ exe: spike, steps: plan.stepsJson, mode: 'window', recordDir: SPIKE_DIR });
    run.ready = spawned.ready;
    run.args = spawned.launch.args;
    run.seed = { path: spawned.launch.seedPath, content: spawned.launch.seedContent, sha256: spawned.launch.seedSha256 };
    run.reading1 = spawned.launch.snapshotBefore;
    const exited = new Promise((resolve) => spawned.child.once('exit', (code, signal) => resolve({ code, signal })));

    // FR-008: clock_sync x 50 at the start of the run.
    const exchanges = [];
    for (let i = 0; i < CLOCK_EXCHANGES; i++) {
      const t0 = process.hrtime.bigint();
      const r = await spawned.client.call('clock_sync', { t0: String(t0) });
      const t1 = process.hrtime.bigint();
      exchanges.push({ t0, s: BigInt(r.s), t1 });
    }
    run.clock = { exchanges, calibration: m.clock.calibrate(exchanges), count: CLOCK_EXCHANGES,
      domain: 'spike std::chrono::steady_clock and Node process.hrtime.bigint(), both QueryPerformanceCounter (plan §1.2)' };

    await runPart(plan.partA, plan.offsets.A);
    const win = vars[plan.windowVar];
    run.window = win;

    // The spike's PrintWindow reference capture of the same editor (plan §3.6), before the recording.
    try {
      run.reference = await spawned.client.call('capture', { path: REFERENCE_BMP, label: 'l2-reference' });
      const img = m.image.readBmp(fs.readFileSync(REFERENCE_BMP));
      fs.mkdirSync(FRAMES_DIR, { recursive: true });
      fs.writeFileSync(REFERENCE_PNG, m.png.encodePng(img.rgba, img.w, img.h));
    } catch (err) {
      run.errors.push({ where: 'reference capture', message: err.message, code: err.code });
    }

    obs = await m.obs.obsCapture({
      window: { title: win.title, className: win.className, exe: win.exe },
      recordDir: OBS_RECORD_DIR,
      minSeconds: 60,
      during: async () => runPart(plan.partB, plan.offsets.B),
      log: (line) => console.log(line),
    });
    run.obs = obs;

    await runPart(plan.partC, plan.offsets.C);
    const exit = await Promise.race([exited, new Promise((resolve) => setTimeout(() => resolve(null), 30_000))]);
    exitInfo = exit ?? { code: null, signal: null, timeout: 'the spike did not exit within 30 s after stop' };
  } catch (err) {
    run.errors.push({ where: 'run', name: err.name, message: err.message, code: err.code, data: err.data });
  } finally {
    if (spawned) {
      if (spawned.child.exitCode === null && spawned.child.signalCode === null) {
        spawned.child.kill();
        run.killed = true;
      }
      spawned.client.close();
      // FR-012: the probe root is gone; a marked root left by a kill is deleted here, an unmarked one is left.
      run.probeRootRemovedBySpike = m.launchEnv.checkRemoved(spawned.launch.probeRoot);
      if (!run.probeRootRemovedBySpike) {
        if (fs.existsSync(path.join(spawned.launch.probeRoot, m.launchEnv.MARKER))) {
          fs.rmSync(spawned.launch.probeRoot, { recursive: true, force: true });
          run.probeRootDeletedByLane = true;
        } else {
          run.probeRootLeftInPlace = spawned.launch.probeRoot;
        }
      }
    }
  }
  await new Promise((resolve) => driverLog.end(resolve));
  run.exit = exitInfo;
  const after = await lane.listingsAfter(before);
  lane.writeRecord(LISTINGS_RECORD, toJson({ before, after }));

  // SC-034: the seed before (reading 1), before stop (reading 2) and after (reading 3, the stop reply's listing).
  const stopResult = run.steps.find((s) => s.kind === 'call' && s.method === 'stop')?.result ?? null;
  const norm = (p) => String(p).replace(/\\/g, '/');
  const reading3 = stopResult?.appDataListing?.find((f) => norm(f.relPath) === SEED_REL) ?? null;
  run.seedCheck = {
    seed: run.seed,
    reading1: run.reading1?.updateState ?? null,
    reading2: vars.appdataBeforeStop?.updateState ?? null,
    reading3,
    equal: Boolean(run.seed?.sha256 && reading3 && reading3.sha256 === run.seed.sha256),
    uiStateBeforeStop: vars.appdataBeforeStop?.uiState ?? null,
  };

  // Spike-side facts.
  const logPath = spawned?.launch.logPath ?? null;
  const schedule = run.steps.find((s) => s.kind === 'schedule') ?? null;
  const changes = logPath && fs.existsSync(logPath) && schedule
    ? changeTimes(logPath, schedule.params, plan) : [];
  run.media = { spikeLog: fileFacts(logPath), driverLog: fileFacts(DRIVER_LOG), wav: fileFacts(plan.wavPath), obsFile: fileFacts(obs?.outputPath ?? null),
    reference: fileFacts(REFERENCE_PNG) };

  // Analysis.
  let analysis = null;
  if (obs?.outputPath && fs.existsSync(obs.outputPath) && run.clock && obs.t_active) {
    if (interaction) {
      const tActive = BigInt(obs.t_active);
      interaction.fromVideoNs = interaction.fromNs - tActive;
      interaction.toVideoNs = interaction.toNs - tActive;
    }
    try {
      console.log('Analysing the recording (ffprobe, two decodes); this takes a minute or two.');
      analysis = await analyse(m, { file: obs.outputPath, obs, calibration: run.clock.calibration, changes, plan, slider, interaction });
    } catch (err) {
      run.errors.push({ where: 'analysis', message: err.message });
    }
  } else {
    run.errors.push({ where: 'analysis', message: 'skipped: no OBS file, no clock calibration or no recording origin' });
  }

  // The user's answers: the six frames (plan §3.6), then FR-055.
  const sixAnswers = [];
  if (analysis?.sixFrames) {
    console.log(`Reference (the spike's PrintWindow capture of the editor): ${REFERENCE_PNG}`);
    for (const f of analysis.sixFrames) {
      if (!f.exists) continue;
      console.log(`Frame at ${f.at} of the file (index ${f.index}, gray): ${f.path}`);
      sixAnswers.push({ at: f.at, index: f.index, answer: await askChoice('What does this frame show?', FRAME_ANSWERS) });
    }
  }
  let fr055 = null;
  if (obs?.outputPath) {
    const where = interaction?.fromVideoNs !== undefined
      ? `between ${(Number(interaction.fromVideoNs) / 1e9).toFixed(1)} s and ${(Number(interaction.toVideoNs) / 1e9).toFixed(1)} s`
      : 'during the change series';
    console.log(`Open ${obs.outputPath} in a player and look ${where} of the recording.`);
    fr055 = {
      interactionVideoSeconds: interaction?.fromVideoNs !== undefined
        ? [Number(interaction.fromVideoNs) / 1e9, Number(interaction.toVideoNs) / 1e9] : null,
      menu: await askChoice('Does the option menu appear in the recording?', ['yes', 'no']),
      tooltip: await askChoice('Does the tooltip appear in the recording?', ['yes', 'no']),
      answeredBy: 'the user (FR-055); the agent claims nothing from the metrics',
    };
  }

  // Records.
  const loadResult = run.steps.find((s) => s.kind === 'call' && s.method === 'load')?.result ?? null;
  const env = envRecord({ plan, loadResult, spike, tools, obsVersions: obs?.versions ?? null });
  const editorOpen = plan.editorVar ? vars[plan.editorVar] : null;
  const sc033 = {
    clientSize: run.window?.clientSize ?? null,
    monitorScale: run.window?.monitorScale ?? null,
    editorOpen,
    referenceContentScale: run.reference?.contentScale ?? null,
  };
  const calibrationRecord = run.clock ? {
    offsetNs: run.clock.calibration.offsetNs,
    boundNs: run.clock.calibration.boundNs,
    minRttNs: run.clock.calibration.minRttNs,
    exchanges: run.clock.count,
    domain: run.clock.domain,
  } : null;
  const origin = 'Node process.hrtime.bigint() at the arrival of RecordStateChanged {outputActive: true} (obs-probe.mjs t_active)';

  writeP1('P1-05', {
    lane: 'L2',
    changesLogged: changes.length,
    scheduledEqualsApplied: changes.length > 0 && changes.every((c) => c.scheduledSample === c.appliedSample),
    mapping: analysis?.mapping ?? null,
    fr035: analysis?.fr035 ?? null,
    budget: analysis?.budget ?? null,
    calibration: calibrationRecord,
    origin,
    sc033,
  }, env);
  writeP1('P1-14', {
    lane: 'L2',
    notRunningCase: run.notRunningCase,
    portable: run.portable,
    items: obs ? fr050Items(obs, analysis, sixAnswers) : null,
    startDelay: obs ? {
      sendToActiveMs: obs.startDelayMs,
      firstFrameInFile: { formatStartTime: analysis?.ffprobe?.formatStartTime ?? null, firstPacketPtsTime: analysis?.ffprobe?.firstPacketPtsTime ?? null },
      firstFrameOnNodeClock: 'not observable without a slate (FR-054); bounded above by t_send -> t_active under FR-054\'s stated assumption',
    } : null,
    skipped: obs ? skippedShares(obs) : null,
    file: analysis ? { ...analysis.file, ffprobe: analysis.ffprobe, wallClock: analysis.wallClock, frameStats: analysis.frameStats } : null,
    identical: analysis?.identical ?? null,
    contentShares: analysis?.contentShares ?? null,
    sixFrames: analysis?.sixFrames?.map((f) => ({ ...f, answer: sixAnswers.find((a) => a.index === f.index)?.answer ?? null })) ?? null,
    reference: { capture: run.reference ?? null, png: run.media.reference },
    isolation: obs?.isolation ?? null,
    leftBehind: obs?.isolation?.leftoverCollection ?? null,
    obs,
  }, env);
  writeP1('P1-17', {
    lane: 'L2',
    avOffset: analysis?.avOffset ?? null,
    calibration: calibrationRecord,
    origin,
    originErrorBoundMs: obs?.startDelayMs ?? null,
  }, env);
  writeP1('P1-18', { lane: 'L2', fr055, recording: run.media.obsFile }, env);
  lane.writeRecord(RUN_RECORD, toJson({ ...run, vars, listingsOutcome: after.outcome }));

  // The lane record.
  const item = (k) => (obs ? fr050Items(obs, analysis, sixAnswers)[k]?.verdict ?? 'n/a' : 'n/a');
  const delay = analysis?.fr035?.delay;
  const ok = run.errors.length === 0 && obs?.ok === true && exitInfo?.code === 0;
  const lines = [
    '# L2 — OBS window capture',
    '',
    `- Written: ${new Date().toISOString()}`,
    `- User confirmed the run: yes (${confirmedAt}); OBS portable: ${run.portable}; password variable set: ${passwordSet ? 'yes' : 'no'}`,
    `- OBS not running case: ${run.notRunningCase?.pass ? 'pass' : 'fail'} (${run.notRunningCase?.elapsedMs?.toFixed(0)} ms)`,
    `- OBS: ${obs?.versions?.obsVersion ?? 'n/a'}, obs-websocket ${obs?.versions?.obsWebSocketVersion ?? 'n/a'}; probe ok: ${obs?.ok ?? false}${obs?.abortReason ? `; stopped: ${obs.abortReason}` : ''}`,
    `- FR-050 items: 1 ${item('item1')}, 3 ${item('item3')}, 4 ${item('item4')}, 5 ${item('item5')}, 6 ${item('item6')}; item 2 assessed (P1-14)`,
    `- Clock: offset ${calibrationRecord?.offsetNs ?? 'n/a'} ns, bound ${calibrationRecord?.boundNs ?? 'n/a'} ns over ${CLOCK_EXCHANGES} exchanges`,
    `- FR-035 delay (including origin error): median ${delay?.medianMs ?? 'n/a'} ms, max ${delay?.maxMs ?? 'n/a'} ms, ${delay?.count ?? 0} of ${delay?.of ?? 0} changes`,
    `- A/V offset (P1-17): median ${analysis?.avOffset?.medianMs ?? 'n/a'} ms; budget ${analysis?.budget?.totalMs ?? 'n/a'} ms`,
    `- Identical share over the moving interval: ${analysis?.identical?.share ?? 'n/a'}`,
    `- Six frames: ${sixAnswers.map((a) => `${a.at} ${a.answer}`).join(', ') || 'n/a'}`,
    `- FR-055: menu ${fr055?.menu ?? 'n/a'}, tooltip ${fr055?.tooltip ?? 'n/a'}`,
    `- SC-034 seed SHA-256 before = after: ${run.seedCheck.equal}`,
    `- SC-033: client ${JSON.stringify(sc033.clientSize)}, reference content scale ${sc033.referenceContentScale ?? 'n/a'}`,
    `- OBS isolation: profile restored ${obs?.isolation?.restoredProfile ?? 'n/a'}, collection restored ${obs?.isolation?.restoredCollection ?? 'n/a'}, `
      + `video settings equal ${obs?.isolation?.videoSettingsEqual ?? 'n/a'}, record directory equal ${obs?.isolation?.recordDirectoryEqual ?? 'n/a'}, `
      + `probe profile removed ${obs?.isolation?.removedProfile ?? 'n/a'}, left behind: ${obs?.isolation?.leftoverCollection ?? 'nothing'}`,
    `- Spike exit: ${exitInfo ? JSON.stringify(exitInfo) : 'none'}; probe root removed by the spike: ${run.probeRootRemovedBySpike ?? 'n/a'}`,
    `- FR-013 listings: ${after.outcome} (\`${LISTINGS_RECORD}\`)`,
    `- Errors: ${run.errors.length ? run.errors.map((e) => `${e.where}: ${e.message}`).join('; ') : 'none'}`,
    `- Records: \`${RECORDS}/P1-05\`, \`P1-14\`, \`P1-17\`, \`P1-18\` (result.json, env.json, command.txt); run detail \`${RUN_RECORD}\``,
    `- Media: ${Object.values(run.media).filter((f) => f.exists).map((f) => `\`${f.path}\` ${f.size} bytes sha256 ${f.sha256}`).join('; ') || 'none'}`,
    `- Outcome: **${ok ? 'run complete' : 'not complete'}**`,
    '',
  ];
  lane.writeRecord(LANE_RECORD, lines.join('\n'));
  console.log(`Wrote ${LANE_RECORD} and the P1-05, P1-14, P1-17, P1-18 records.`);
  if (obs?.isolation?.leftoverCollection && run.portable !== 'yes') {
    console.log(`OBS keeps the scene collection "${obs.isolation.leftoverCollection}": obs-websocket 5 has no request that removes a`);
    console.log('collection (DS8). Delete it in OBS (Scene Collection menu) if you do not want it.');
  }
  return ok ? 0 : 1;
}

async function main() {
  const { dryRun: isDry } = lane.parseLaneArgs(process.argv.slice(2));
  return isDry ? dryRun() : realRun();
}

if (require.main === module) {
  main().then(
    (code) => { process.exitCode = code; },
    (err) => {
      console.error(`lane-l2-obs-capture: ${err.stack || err}`);
      process.exitCode = 2;
    },
  );
}

module.exports = { fr055TargetSample };
