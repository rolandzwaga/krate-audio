// Lane L4: unattended and locked runs (specs/krate-demo-phase1 task T049; plan §10 row L4, §3.6, §3.10; spec FR-056,
// SC-024, SC-034). Run by the main loop only, after asking the user (L-MAIN). No agent runs it without --dry-run.
//
// The L2 setup twice: the spike in window mode, seeded, on l2-l3-change-series.json, with its own clock_sync x50 and
// calibration, recorded by OBS through capture/obs-probe.mjs obsCapture. Run 1 is hands-off; before run 2 the script
// prints "Lock the workstation (Win+L) now" and waits 15 s. No prompt runs while a run is in progress: the step file's
// pause steps are removed, and every prompt a probe module asks for is answered at once and recorded.
// After both runs, unattended, it records per run (FR-056 outcomes 1 to 3, plan §3.6):
//   - completion (spike exit 0, every step answered);
//   - WAV completeness: wav.mjs not truncated, frames = blocks x 256 (blocks from the spike log's stop_step 3);
//   - the OBS file's frame count against its duration and against the run's interval (ffprobe);
//   - contentShares (frames.mjs) over every whole frame and over the client rect mapped from GetSceneItemTransform;
//   - the SC-034 seed readings 1 to 3.
// Only then does it ask the six-frame question per run (FR-056 outcome 4, §3.6), which touches no running process.
//
// Records: specs/krate-demo/probes/records/P1-19/ (command.txt, env.json, result.json, listings-*.json) and
// specs/krate-demo-phase1/evidence/records/l4.md. Media and logs: F:/tmp/krate-demo-probes/P1-19/run<N>/ (DS4).
//
// Usage: node specs/krate-demo-phase1/evidence/lane-l4-unattended.js [--dry-run]
// CommonJS; the .mjs probe modules are imported dynamically. Node built-ins only (FR-081).
'use strict';

const crypto = require('node:crypto');
const { execFileSync } = require('node:child_process');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { pathToFileURL } = require('node:url');

const lane = require('./lane-common.js');

const PROBES = path.join(lane.repoRoot, 'apps', 'krate-demo', 'probes');
const STEP_FILE = path.join(PROBES, 'host-spike', 'steps', 'l2-l3-change-series.json');
const MEDIA_ROOT = 'F:/tmp/krate-demo-probes/P1-19';
const RECORD_DIR = 'specs/krate-demo/probes/records/P1-19';
const LANE_RECORD = 'specs/krate-demo-phase1/evidence/records/l4.md';
const COMMAND = 'node specs/krate-demo-phase1/evidence/lane-l4-unattended.js';

const CLOCK_SYNC_EXCHANGES = 50;
const LOCK_WAIT_MS = 15_000;
const SAMPLE_BLOCK = 256; // the spike's block size (step file `load` params, plan §3.3)
const SIX_PERCENTS = [0, 20, 40, 60, 80, 100]; // plan §3.6 "Judged by the user"
const SIX_ANSWERS = ['editor', 'black', 'lock screen', 'other'];
// obs-probe.mjs step 5 sets the probe profile's canvas to 1920 x 1080 (plan §3.6) and records it in
// probeSettings.videoSettings; the rect maps from that canvas into the file's frame.
const OBS_CANVAS = { w: 1920, h: 1080 };
// libobs alignment bits: OBS_ALIGN_LEFT (1 << 0) | OBS_ALIGN_TOP (1 << 2); the transform keys are plan §1.2 (plan.md:120).
const OBS_ALIGN_TOP_LEFT = 5;

const RUNS = [
  { n: 1, kind: 'hands-off', lockFirst: false },
  { n: 2, kind: 'locked', lockFirst: true },
];

const MODULES = {
  driver: path.join(PROBES, 'driver', 'probe-driver.mjs'),
  launchEnv: path.join(PROBES, 'driver', 'launch-env.mjs'),
  clock: path.join(PROBES, 'analysis', 'clock.mjs'),
  frames: path.join(PROBES, 'analysis', 'frames.mjs'),
  video: path.join(PROBES, 'analysis', 'video.mjs'),
  wav: path.join(PROBES, 'analysis', 'wav.mjs'),
  png: path.join(PROBES, 'analysis', 'png.mjs'),
  image: path.join(PROBES, 'analysis', 'image.mjs'),
  obsClient: path.join(PROBES, 'capture', 'obs-client.mjs'),
  obsProbe: path.join(PROBES, 'capture', 'obs-probe.mjs'),
};

// The exports this lane calls, checked by the dry run.
const REQUIRED_EXPORTS = {
  driver: ['validateSteps', 'runSteps', 'launchSpike'],
  launchEnv: ['checkRemoved', 'MARKER'],
  clock: ['calibrate'],
  frames: ['classifyFrame', 'frameStats'],
  video: ['ffprobeJson', 'countFramesArgs', 'decodeFrames', 'toolPath'],
  wav: ['readWav'],
  png: ['encodePng'],
  image: ['readBmp'],
  obsClient: ['ObsClient'],
  obsProbe: ['obsCapture'],
};

async function importAll() {
  const mods = {};
  for (const [key, file] of Object.entries(MODULES)) {
    mods[key] = await import(pathToFileURL(file).href);
    for (const name of REQUIRED_EXPORTS[key]) {
      if (mods[key][name] === undefined) throw new Error(`${path.relative(lane.repoRoot, file)} does not export ${name}`);
    }
  }
  return mods;
}

// ---------------------------------------------------------------------------------------------------------------
// Step file: the L2 change series, split around the recording, with no pause and the run's own WAV.
// ---------------------------------------------------------------------------------------------------------------
function runStepFiles(stepsJson, wavPath) {
  const steps = stepsJson.steps
    .filter((s) => s.pause === undefined)
    .map((s) => (s.call === 'process_start' ? { ...s, params: { ...s.params, wavPath } } : s));
  const scheduleAt = steps.findIndex((s) => s.schedule !== undefined);
  const snapshotAt = steps.findIndex((s) => s.snapshot !== undefined);
  if (scheduleAt < 1 || snapshotAt <= scheduleAt) {
    throw new Error('l2-l3-change-series.json: expected setup steps, then a schedule, then a snapshot before stop');
  }
  const part = (list) => ({ ...stepsJson, steps: list });
  return {
    before: part(steps.slice(0, scheduleAt)), // load, process_start, editor_open, window_info
    during: part(steps.slice(scheduleAt, snapshotAt)), // the change series and its wait: recorded by OBS
    after: part(steps.slice(snapshotAt)), // snapshot (reading 2), stop (reading 3)
  };
}

function validateRunFiles(mods, stepsJson) {
  mods.driver.validateSteps(stepsJson, { allowPause: true });
  const files = runStepFiles(stepsJson, `${MEDIA_ROOT}/run1/run1.wav`);
  for (const f of Object.values(files)) mods.driver.validateSteps(f, { allowPause: true });
  return files;
}

// ---------------------------------------------------------------------------------------------------------------
// Small helpers.
// ---------------------------------------------------------------------------------------------------------------
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const toJson = (value) => `${JSON.stringify(value, (_k, v) => (typeof v === 'bigint' ? v.toString() : v), 2)}\n`;

function sha256File(file) {
  return new Promise((resolve, reject) => {
    const hash = crypto.createHash('sha256');
    fs.createReadStream(file).on('error', reject).on('data', (c) => hash.update(c)).on('end', () => resolve(hash.digest('hex')));
  });
}

async function mediaEntry(file) {
  if (!file || !fs.existsSync(file)) return { path: file ?? null, present: false };
  return { path: file, present: true, size: fs.statSync(file).size, sha256: await sha256File(file) };
}

function readLogLines(file) {
  if (!fs.existsSync(file)) return [];
  const out = [];
  for (const line of fs.readFileSync(file, 'utf8').split(/\r?\n/)) {
    if (line.trim() === '') continue;
    try {
      out.push(JSON.parse(line));
    } catch {
      // A torn last line of a killed spike is not a record line.
    }
  }
  return out;
}

function bundleBinary(bundle) {
  const dir = path.join(bundle, 'Contents', 'x86_64-win');
  if (!fs.existsSync(dir)) return null;
  const name = fs.readdirSync(dir).find((f) => f.toLowerCase().endsWith('.vst3'));
  return name ? path.join(dir, name) : null;
}

function withoutObsPassword(env) {
  const copy = { ...env };
  for (const key of Object.keys(copy)) if (key.toUpperCase() === 'KRATE_DEMO_OBS_PASSWORD') delete copy[key];
  return copy;
}

// ---------------------------------------------------------------------------------------------------------------
// One run: launch, clock_sync x50, OBS recording of the change series, stop. No prompt waits on a person.
// ---------------------------------------------------------------------------------------------------------------
async function oneRun(mods, stepsJson, run) {
  const dir = `${MEDIA_ROOT}/run${run.n}`;
  fs.rmSync(dir, { recursive: true, force: true });
  fs.mkdirSync(dir, { recursive: true });
  const wavPath = `${dir}/run${run.n}.wav`;
  const files = runStepFiles(stepsJson, wavPath);
  const driverLogPath = `${dir}/driver-log.jsonl`;
  const driverLog = fs.createWriteStream(driverLogPath);
  const log = (entry) => {
    const fields = entry !== null && typeof entry === 'object' ? entry : { message: String(entry) };
    driverLog.write(`${JSON.stringify({ t: Date.now(), ...fields }, (_k, v) => (typeof v === 'bigint' ? v.toString() : v))}\n`);
  };
  const promptsDuringRun = [];
  const noPrompt = async (text) => {
    promptsDuringRun.push(String(text));
    log({ event: 'prompt-answered-unattended', text: String(text) });
    return '';
  };

  const out = { n: run.n, kind: run.kind, dir, wavPath, driverLogPath, promptsDuringRun, ok: false };
  const vars = {};
  let spawned;
  try {
    spawned = await mods.driver.launchSpike({
      exe: lane.spikeExe(),
      steps: stepsJson,
      mode: 'window',
      recordDir: dir,
      seed: true,
      baseEnv: withoutObsPassword(process.env),
    });
    out.args = spawned.launch.args;
    out.ready = spawned.ready;
    out.logPath = spawned.launch.logPath;
    out.seed = { path: spawned.launch.seedPath, content: spawned.launch.seedContent, sha256: spawned.launch.seedSha256 };
    out.reading1 = spawned.launch.snapshotBefore;
    const exited = new Promise((resolve) => spawned.child.once('exit', (code, signal) => resolve({ code, signal })));
    const common = {
      client: spawned.client,
      prompt: noPrompt,
      vars,
      log,
      modulePath: spawned.launch.modulePath,
      appData: spawned.launch.appData,
    };

    const before = await mods.driver.runSteps(files.before, common);
    out.load = before.records.find((r) => r.method === 'load')?.result ?? null;
    out.window = vars.window;
    out.editor = vars.editor;

    // FR-008: this run's own clock calibration.
    const exchanges = [];
    for (let i = 0; i < CLOCK_SYNC_EXCHANGES; i++) {
      const t0 = process.hrtime.bigint();
      const reply = await spawned.client.call('clock_sync', { t0: t0.toString() });
      const t1 = process.hrtime.bigint();
      exchanges.push({ t0, s: BigInt(reply.s), t1 });
    }
    out.clockSync = { exchanges, calibration: mods.clock.calibrate(exchanges) };

    // The PrintWindow reference beside the six frames (plan §3.6). A capture refused on a locked desktop is recorded.
    const refBmp = `${dir}/reference.bmp`;
    try {
      out.reference = { result: await spawned.client.call('capture', { path: refBmp, label: `l4-run${run.n}-reference` }) };
      const img = mods.image.readBmp(fs.readFileSync(refBmp));
      fs.writeFileSync(`${dir}/reference.png`, mods.png.encodePng(img.rgba, img.w, img.h));
      out.reference.png = `${dir}/reference.png`;
    } catch (err) {
      out.reference = { error: { message: err.message, code: err.code, data: err.data } };
    }

    const win = vars.window;
    const interval = {};
    out.obs = await mods.obsProbe.obsCapture({
      window: { title: win.title, className: win.className, exe: win.exe },
      recordDir: dir,
      minSeconds: 60,
      during: async () => {
        interval.start = process.hrtime.bigint();
        const during = await mods.driver.runSteps(files.during, common);
        interval.end = process.hrtime.bigint();
        out.schedule = { vars: vars.schedule, records: during.records };
      },
      log,
      prompt: noPrompt,
    });
    out.intervalSeconds = interval.end !== undefined ? Number(interval.end - interval.start) / 1e9 : null;

    const after = await mods.driver.runSteps(files.after, common);
    out.reading2 = vars.appdataBeforeStop;
    const stop = after.records.find((r) => r.method === 'stop')?.result ?? null;
    out.stopSteps = stop?.steps ?? null;
    out.reading3 = stop?.appDataListing ?? null;

    const exit = await Promise.race([exited, sleep(30_000).then(() => null)]);
    if (exit === null) throw new Error('the spike did not exit within 30 s after stop');
    out.exitCode = exit.code;
    // obsCapture records its own failure (ok false, abortReason; a failure inside `during` lands there too).
    out.ok = exit.code === 0 && out.obs?.ok === true && interval.end !== undefined;
    if (out.obs?.ok !== true) out.error = { name: 'ObsCapture', message: `obsCapture: ${out.obs?.abortReason ?? 'not ok'}` };
  } catch (err) {
    out.error = { name: err.name, message: err.message, code: err.code, data: err.data };
  } finally {
    if (spawned) {
      if (spawned.child.exitCode === null && spawned.child.signalCode === null) spawned.child.kill();
      spawned.client.close();
      out.exitCode ??= spawned.child.exitCode;
      const root = spawned.launch.probeRoot;
      out.checkRemoved = mods.launchEnv.checkRemoved(root);
      out.deletedByLauncher = false;
      if (!out.checkRemoved && fs.existsSync(path.join(root, mods.launchEnv.MARKER))) {
        fs.rmSync(root, { recursive: true, force: true });
        out.deletedByLauncher = true;
      }
    }
    await new Promise((resolve) => driverLog.end(resolve));
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Analysis of one run (unattended): WAV, OBS file, content shares, six frames, seed readings.
// ---------------------------------------------------------------------------------------------------------------
function wavOutcome(mods, run) {
  const stop3 = readLogLines(run.logPath ?? `${run.dir}/spike-log.jsonl`)
    .find((l) => l.event === 'stop_step' && l.step === 3);
  const blocks = stop3 ? Number(stop3.blocks) : null;
  if (!fs.existsSync(run.wavPath)) return { present: false, complete: false, blocks };
  const w = mods.wav.readWav(fs.readFileSync(run.wavPath));
  const expectedFrames = blocks === null ? null : blocks * SAMPLE_BLOCK;
  return {
    present: true,
    truncated: w.truncated,
    sampleRate: w.sampleRate,
    channels: w.channels,
    frames: w.frames,
    blocks,
    expectedFrames,
    loggedFrames: stop3 ? Number(stop3.frames) : null,
    graceful: stop3 ? stop3.graceful : null,
    complete: !w.truncated && w.frames > 0 && expectedFrames !== null && w.frames === expectedFrames,
  };
}

// The client rect in the file, from obsCapture's GetSceneItemTransform (keys: plan.md:120). Only an unrotated,
// top-left aligned item without bounds maps by position and size; anything else is recorded as not mapped, never guessed.
function mappedRect(obs, frameW, frameH) {
  const t = obs?.transform ?? null;
  if (!t) return { rect: null, reason: 'no transform in the OBS record' };
  if ((t.rotation ?? 0) !== 0) return { rect: null, reason: `rotation ${t.rotation}` };
  if (t.alignment !== undefined && t.alignment !== OBS_ALIGN_TOP_LEFT) return { rect: null, reason: `alignment ${t.alignment}` };
  if (t.boundsType !== undefined && t.boundsType !== 'OBS_BOUNDS_NONE') return { rect: null, reason: `boundsType ${t.boundsType}` };
  const vs = obs?.probeSettings?.videoSettings;
  const sx = frameW / (vs?.baseWidth ?? OBS_CANVAS.w);
  const sy = frameH / (vs?.baseHeight ?? OBS_CANVAS.h);
  const x0 = Math.max(0, Math.round(t.positionX * sx));
  const y0 = Math.max(0, Math.round(t.positionY * sy));
  const x1 = Math.min(frameW, Math.round((t.positionX + t.width) * sx));
  const y1 = Math.min(frameH, Math.round((t.positionY + t.height) * sy));
  if (!(x1 > x0 && y1 > y0)) return { rect: null, reason: 'the mapped rect lies outside the frame' };
  return { rect: { x: x0, y: y0, w: x1 - x0, h: y1 - y0 }, reason: null };
}

async function videoOutcome(mods, run) {
  const file = run.obs?.outputPath;
  if (!file || !fs.existsSync(file)) return { present: false, coversRun: false };
  const counted = await mods.video.ffprobeJson(mods.video.countFramesArgs(file));
  const sizeProbe = await mods.video.ffprobeJson([
    '-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=width,height:format=duration', '-of', 'json', file,
  ]);
  const stream = counted.streams?.[0] ?? {};
  const count = Number(stream.nb_read_frames);
  const [num, den] = String(stream.avg_frame_rate ?? '').split('/').map(Number);
  const fps = den ? num / den : NaN;
  const streamDuration = Number(stream.duration);
  const duration = Number.isFinite(streamDuration) ? streamDuration : Number(sizeProbe.format?.duration);
  const w = Number(sizeProbe.streams?.[0]?.width);
  const h = Number(sizeProbe.streams?.[0]?.height);
  const transform = run.obs?.transform ?? null;
  const { rect, reason } = mappedRect(run.obs, w, h);

  // One gray pass (plan §3.6, video.mjs): whole-frame and rect shares, and the six frames the question shows.
  const picks = SIX_PERCENTS.map((p) => Math.round((p / 100) * (count - 1)));
  const kept = new Map();
  const whole = { frames: 0, black: 0, uniform: 0 };
  const inRect = rect ? { frames: 0, black: 0, uniform: 0 } : null;
  const decoded = await mods.video.decodeFrames(file, { pixFmt: 'gray', w, h }, (frame) => {
    const c = mods.frames.classifyFrame(frame);
    whole.frames++;
    if (c.black) whole.black++;
    if (c.uniform) whole.uniform++;
    if (rect) {
      const r = mods.frames.classifyFrame(frame, { rect });
      inRect.frames++;
      if (r.black) inRect.black++;
      if (r.uniform) inRect.uniform++;
    }
    if (picks.includes(frame.index)) kept.set(frame.index, frame.data);
  });

  const six = [];
  for (const [i, pct] of SIX_PERCENTS.entries()) {
    const data = kept.get(picks[i]);
    const png = `${run.dir}/frame-${String(pct).padStart(3, '0')}.png`;
    if (!data) {
      six.push({ percent: pct, frame: picks[i], path: null });
      continue;
    }
    const rgba = new Uint8Array(w * h * 4);
    for (let p = 0; p < w * h; p++) {
      rgba[p * 4] = data[p];
      rgba[p * 4 + 1] = data[p];
      rgba[p * 4 + 2] = data[p];
      rgba[p * 4 + 3] = 255;
    }
    fs.writeFileSync(png, mods.png.encodePng(rgba, w, h));
    six.push({ percent: pct, frame: picks[i], path: png });
  }

  return {
    present: true,
    file,
    ffprobe: { nb_read_frames: count, avg_frame_rate: stream.avg_frame_rate ?? null, duration, width: w, height: h },
    decodedFrames: decoded.frames,
    vsFileDuration: mods.frames.frameStats(count, duration, fps),
    vsRunInterval: run.intervalSeconds ? mods.frames.frameStats(count, run.intervalSeconds, fps) : null,
    runIntervalSeconds: run.intervalSeconds,
    coversRun: count > 0 && run.intervalSeconds !== null && duration >= run.intervalSeconds,
    transform,
    rect,
    rectNotMapped: reason,
    contentShares: { whole, rect: inRect },
    sixFrames: six,
  };
}

function seedOutcome(run, plugin) {
  const suffix = `Krate Audio/${plugin}/update_state.json`;
  const r3 = (run.reading3 ?? []).find((f) => String(f.relPath).replace(/\\/g, '/') === suffix) ?? 'absent';
  const r1 = run.reading1?.updateState ?? 'absent';
  const r2 = run.reading2?.updateState ?? 'absent';
  return {
    seedPath: run.seed?.path ?? null,
    seedContent: run.seed?.content ?? null,
    seedSha256: run.seed?.sha256 ?? null,
    reading1: r1,
    reading2: r2,
    reading3: r3,
    unchanged: typeof r1 === 'object' && typeof r3 === 'object' && r1.sha256 === r3.sha256 && r1.sha256 === run.seed?.sha256,
  };
}

async function analyse(mods, run, plugin) {
  const a = { wav: null, video: null, seed: null, errors: [] };
  try {
    a.wav = wavOutcome(mods, run);
  } catch (err) {
    a.errors.push(`wav: ${err.message}`);
  }
  try {
    a.video = await videoOutcome(mods, run);
  } catch (err) {
    a.errors.push(`video: ${err.message}`);
  }
  a.seed = seedOutcome(run, plugin);
  a.media = [];
  for (const f of [run.wavPath, run.logPath, `${run.dir}/spike-stderr.txt`, run.driverLogPath, run.obs?.outputPath,
    `${run.dir}/reference.bmp`, `${run.dir}/reference.png`, ...(a.video?.sixFrames ?? []).map((s) => s.path)]) {
    if (f) a.media.push(await mediaEntry(f));
  }
  return a;
}

// ---------------------------------------------------------------------------------------------------------------
// Records.
// ---------------------------------------------------------------------------------------------------------------
function envRecord(runs, bundle) {
  const bin = bundleBinary(bundle);
  const exe = lane.spikeExe();
  const load = runs.find((r) => r.load)?.load ?? null;
  let head = 'unknown';
  try {
    head = execFileSync('git', ['rev-parse', 'HEAD'], { cwd: lane.repoRoot, encoding: 'utf8' }).trim();
  } catch (err) {
    head = `git failed: ${err.message}`;
  }
  return {
    commitSha: head,
    module: { bundle, binary: bin, size: bin ? fs.statSync(bin).size : null, mtime: bin ? fs.statSync(bin).mtime.toISOString() : null },
    classId: load?.classInfo?.cid ?? null,
    pluginVersion: load?.classInfo?.version ?? null,
    windowsBuild: { release: os.release(), version: os.version() },
    tools: {
      node: process.version,
      spikeExe: { path: exe, mtime: fs.existsSync(exe) ? fs.statSync(exe).mtime.toISOString() : null },
      obs: runs.find((r) => r.obs?.versions)?.obs.versions ?? null,
    },
  };
}

function outcomes(run, a) {
  return {
    completed: run.ok === true,
    wavComplete: a.wav?.complete === true,
    obsFramesWholeRun: a.video?.coversRun === true,
    framesShow: run.sixAnswers ?? 'pending: the six-frame question',
  };
}

function laneMarkdown(result) {
  const lines = ['# Lane L4 — unattended and locked runs', '', `- **Command:** \`${COMMAND}\``,
    `- **Started:** ${result.startedAt}`, `- **Finished:** ${result.finishedAt ?? 'pending'}`,
    `- **FR-013 listings:** ${result.listings?.outcome ?? 'not taken'}`,
    `- **Record:** \`${RECORD_DIR}/result.json\``, ''];
  for (const r of result.runs) {
    const o = r.outcomes;
    const v = r.analysis?.video;
    const w = r.analysis?.wav;
    lines.push(`## Run ${r.n} (${r.kind})`, '',
      `- **Spike completed:** ${o.completed ? 'yes' : 'no'} (exit ${r.exitCode ?? 'none'})${r.error ? `; error: ${r.error.message}` : ''}`,
      `- **WAV complete:** ${o.wavComplete ? 'yes' : 'no'} (truncated ${w?.truncated ?? 'n/a'}, frames ${w?.frames ?? 'n/a'}, blocks x 256 = ${w?.expectedFrames ?? 'n/a'})`,
      `- **OBS frames for the whole run:** ${o.obsFramesWholeRun ? 'yes' : 'no'} (frames ${v?.ffprobe?.nb_read_frames ?? 'n/a'}, duration ${v?.ffprobe?.duration ?? 'n/a'} s, run interval ${v?.runIntervalSeconds ?? 'n/a'} s, rate ${v?.ffprobe?.avg_frame_rate ?? 'n/a'})`,
      `- **contentShares (whole):** ${v?.contentShares ? JSON.stringify(v.contentShares.whole) : 'n/a'}`,
      `- **contentShares (mapped rect):** ${v?.contentShares?.rect ? JSON.stringify(v.contentShares.rect) : `not mapped (${v?.rectNotMapped ?? 'no video'})`}`,
      `- **Frames show (the user's six answers):** ${Array.isArray(o.framesShow) ? o.framesShow.map((x) => `${x.percent} %: ${x.answer}`).join('; ') : o.framesShow}`,
      `- **Seed unchanged (SC-034, readings 1 and 3):** ${r.analysis?.seed?.unchanged ? 'yes' : 'no'}`,
      `- **Prompts during the run:** ${r.promptsDuringRun.length === 0 ? 'none' : r.promptsDuringRun.join(' | ')}`,
      `- **Probe root removed:** ${r.checkRemoved ? 'yes' : `no${r.deletedByLauncher ? ' (deleted by the lane)' : ''}`}`,
      `- **Analysis errors:** ${r.analysis?.errors?.length ? r.analysis.errors.join('; ') : 'none'}`, '');
  }
  if (result.leftoverNote) lines.push(result.leftoverNote, '');
  return `${lines.join('\n')}\n`;
}

function writeRecords(result) {
  lane.writeRecord(`${RECORD_DIR}/result.json`, toJson(result));
  lane.writeRecord(LANE_RECORD, laneMarkdown(result));
}

async function askSix(run) {
  const answers = [];
  const frames = run.analysis?.video?.sixFrames ?? [];
  if (frames.length === 0) return 'no frames: the OBS file was not analysed';
  const ref = run.reference?.png ? ` (the editor as the spike captured it: ${run.reference.png})` : '';
  console.log(`\nRun ${run.n} (${run.kind})${ref}:`);
  for (const f of frames) {
    if (!f.path) {
      answers.push({ percent: f.percent, frame: f.frame, answer: 'no frame decoded' });
      continue;
    }
    let answer = null;
    while (answer === null) {
      const text = String(await lane.ask(`  Frame at ${f.percent} % (${f.path}): ${SIX_ANSWERS.join(' / ')}? `)).trim().toLowerCase();
      if (text === '') {
        answer = 'no answer';
      } else if (SIX_ANSWERS.includes(text)) {
        answer = text;
      } else if (text === 'lock') {
        answer = 'lock screen';
      } else {
        console.log(`  Please answer one of: ${SIX_ANSWERS.join(', ')}.`);
      }
    }
    answers.push({ percent: f.percent, frame: f.frame, path: f.path, answer });
  }
  return answers;
}

// ---------------------------------------------------------------------------------------------------------------
// Main.
// ---------------------------------------------------------------------------------------------------------------
function printPlan(stepsJson, bundle, exe) {
  const sched = stepsJson.steps.find((s) => s.schedule)?.schedule;
  const last = Math.max(...(sched?.entries ?? []).map((e) => e.offset), ((sched?.changes?.values?.length ?? 1) - 1)
    * (sched?.changes?.everySamples ?? 0) + (sched?.changes?.offset ?? 0));
  const seconds = ((sched?.startDelaySamples ?? 0) + last) / 48000;
  console.log([
    'Lane L4 (unattended and locked, about 6 minutes; plan §10):',
    `  spike:  ${exe}  [${fs.existsSync(exe) ? 'present' : 'MISSING'}]`,
    `  module: ${bundle}  [${fs.existsSync(bundle) ? 'present' : 'MISSING'}]`,
    `  steps:  ${path.relative(lane.repoRoot, STEP_FILE)} without its pause steps (no prompt during a run)`,
    `  series: one held note and ${sched?.changes?.values?.length ?? 0} changes of parameter ${sched?.changes?.id}, about ${seconds.toFixed(1)} s per run`,
    '  1. FR-013 listings and Krate module processes before.',
    `  2. Run 1, hands-off: spike in window mode (seeded), clock_sync x${CLOCK_SYNC_EXCHANGES} and calibration, a PrintWindow`,
    '     reference, OBS (obs-probe.mjs obsCapture) recording the change series, snapshot, stop.',
    `  3. Prints "Lock the workstation (Win+L) now" and waits ${LOCK_WAIT_MS / 1000} s.`,
    '  4. Run 2, locked: the same as run 1.',
    '  5. Unattended analysis per run: completion, WAV (not truncated, frames = blocks x 256), the OBS frame count',
    '     against its duration and the run interval (ffprobe), contentShares whole and on the mapped rect, six frames.',
    '  6. FR-013 listings after; records under specs/krate-demo/probes/records/P1-19/ and evidence/records/l4.md;',
    `     media under ${MEDIA_ROOT}/.`,
    '  7. When you are back: the six-frame question per run (editor / black / lock screen / other).',
  ].join('\n'));
}

async function preflight(mods, bundle, exe) {
  const problems = [];
  if (!fs.existsSync(exe)) problems.push(`the spike is missing: ${exe} (build it with L-SPIKE)`);
  if (!fs.existsSync(bundle)) problems.push(`the Profundum bundle is missing: ${bundle} (run lane L0)`);
  try {
    execFileSync(mods.video.toolPath('ffprobe'), ['-version'], { stdio: 'ignore', windowsHide: true });
  } catch {
    problems.push('ffprobe does not run: install FFmpeg on PATH or set KRATE_DEMO_FFMPEG to its folder');
  }
  try {
    const obs = await mods.obsClient.ObsClient.connect();
    await obs.request('GetVersion');
    obs.close();
  } catch (err) {
    problems.push(`OBS is not reachable on the local websocket (port 4455): start OBS with its websocket enabled and set KRATE_DEMO_OBS_PASSWORD in this shell (${err.message})`);
  }
  return problems;
}

async function main(argv) {
  const { dryRun } = lane.parseLaneArgs(argv);
  const mods = await importAll();
  const stepsJson = JSON.parse(fs.readFileSync(STEP_FILE, 'utf8'));
  validateRunFiles(mods, stepsJson);
  const bundle = path.resolve(lane.repoRoot, stepsJson.module);
  const exe = lane.spikeExe();

  // Plan §3.10 step 1.
  printPlan(stepsJson, bundle, exe);
  console.log('Never open the preset browser (plan §6). Keep the pointer and keyboard off the machine during the runs.');
  if (dryRun) {
    console.log(`Dry run: ${Object.keys(MODULES).length} modules imported, the step file and its three run parts validated; nothing spawned.`);
    return 0;
  }

  const problems = await preflight(mods, bundle, exe);
  if (problems.length > 0) {
    for (const p of problems) console.log(`Cannot start: ${p}`);
    return 1;
  }
  // Plan §3.10 step 2.
  await lane.confirmOrExit('OBS is running. After you confirm, touch nothing; lock the workstation only when told. Start?');

  const result = { lane: 'L4', command: COMMAND, startedAt: new Date().toISOString(), runs: [] };
  lane.writeRecord(`${RECORD_DIR}/command.txt`, `${COMMAND}\n`);
  // Plan §3.10 step 3.
  const before = await lane.listingsBefore();
  lane.writeRecord(`${RECORD_DIR}/listings-before.json`, toJson(before));
  const finishBy = new Date(Date.now() + 6 * 60_000);
  console.log(`\nNo input is needed until about ${finishBy.toLocaleTimeString()}, except locking the workstation when told.`);

  // Plan §3.10 step 4: both runs first, then the analyses (the lock prompt comes right after run 1).
  const runs = [];
  for (const run of RUNS) {
    if (run.lockFirst) {
      console.log('\x07\nLock the workstation (Win+L) now');
      await sleep(LOCK_WAIT_MS);
    }
    console.log(`Run ${run.n} (${run.kind}) started ${new Date().toLocaleTimeString()}.`);
    runs.push(await oneRun(mods, stepsJson, run));
    console.log(`Run ${run.n} ended: ${runs.at(-1).ok ? 'completed' : `FAILED${runs.at(-1).error ? ` (${runs.at(-1).error.message})` : ''}`}.`);
  }
  for (const run of runs) {
    run.analysis = await analyse(mods, run, stepsJson.plugin);
    run.outcomes = outcomes(run, run.analysis);
  }

  // Plan §3.10 step 5.
  const after = await lane.listingsAfter(before);
  lane.writeRecord(`${RECORD_DIR}/listings-after.json`, toJson(after));
  result.listings = { outcome: after.outcome, before: `${RECORD_DIR}/listings-before.json`, after: `${RECORD_DIR}/listings-after.json` };
  result.env = envRecord(runs, bundle);
  lane.writeRecord(`${RECORD_DIR}/env.json`, toJson(result.env));
  result.runs = runs;
  const leftover = runs.map((r) => r.obs?.isolation?.leftoverCollection).find((x) => x);
  result.leftoverNote = leftover
    ? `OBS: the scene collection "${leftover}" was left behind (obs-websocket has no remove request); delete it in OBS, unless OBS ran portable (DS8).`
    : 'OBS: no probe scene collection was left behind.';
  // Plan §3.10 step 6, the unattended part: written before anyone is asked anything (plan §3.6).
  writeRecords(result);
  console.log(`\nBoth runs are recorded (${RECORD_DIR}/result.json).`);

  // FR-056 outcome 4: asked only now, touching no running process.
  console.log('\nThe six-frame question: open each PNG and answer what it shows.');
  for (const run of runs) {
    run.sixAnswers = await askSix(run);
    run.outcomes = outcomes(run, run.analysis);
    const v = run.analysis?.video;
    run.outcomes.editorVisible = Array.isArray(run.sixAnswers) && run.sixAnswers.every((x) => x.answer === 'editor')
      && v?.contentShares?.whole?.black === 0 && v?.contentShares?.whole?.uniform === 0;
  }
  result.finishedAt = new Date().toISOString();
  writeRecords(result);
  console.log(`\nRecorded: ${RECORD_DIR}/ and ${LANE_RECORD}.`);
  console.log(result.leftoverNote);
  for (const r of runs) {
    console.log(`Run ${r.n} (${r.kind}): completed ${r.outcomes.completed}, WAV complete ${r.outcomes.wavComplete}, `
      + `OBS frames for the whole run ${r.outcomes.obsFramesWholeRun}, editor visible ${r.outcomes.editorVisible}`);
  }
  return runs.every((r) => r.ok) && after.outcome !== 'changed' ? 0 : 1;
}

main(process.argv.slice(2)).then(
  (code) => { process.exitCode = code; },
  (err) => {
    console.error(`lane-l4-unattended: ${err.message}`);
    process.exitCode = 1;
  },
);
