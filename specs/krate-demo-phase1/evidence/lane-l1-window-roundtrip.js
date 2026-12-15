// Lane L1: the window round trip on Profundum's real editor (specs/krate-demo-phase1 plan §10 row L1, task T046;
// FR-031 checks 1 and 3 to 6, FR-034, FR-040, FR-041, FR-044 to FR-047, FR-061 window; SC-011, SC-020, SC-021,
// SC-033, SC-034). A user lane (DS2): no agent runs it without --dry-run.
//
// Session A: l1-window-roundtrip.json, seeded APPDATA. Before the first capture pair one capture is shown to the user
//   (plan R2); a "no" stops the lane and records that the R2 fallback is needed. Then the controlled image pairs of
//   checks 3 and 4 on each control's rect (rects-profundum.json, rect.mjs), PNG crops into records/P1-04/, the check-4
//   text and the user's answer, the check-5 gesture calls from the spike log, the scale calls and the three APPDATA
//   readings (plan §3.4).
// Session B: l1-dedicated-opening.json, unseeded, a fresh APPDATA (FR-045): did a check start, and is a banner visible.
// Session C: ipc-probe.mjs --mode stdout --window (FR-061, P1-21): the window-mode stray stdout count, and whether a
//   console window appeared.
// The FR-013 listings are taken before and after. Usage: node lane-l1-window-roundtrip.js [--dry-run]
// CommonJS; the .mjs modules of apps/krate-demo/probes/ are imported dynamically. Node built-ins only (FR-081).
'use strict';

const { spawn } = require('node:child_process');
const crypto = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const {
  ask, confirmOrExit, listingsBefore, listingsAfter, withLaunchEnv, writeRecord, envRecord, missingEnvFields, spikeExe,
  parseLaneArgs, repoRoot,
} = require('./lane-common.js');

const PROBES = path.join(repoRoot, 'apps', 'krate-demo', 'probes');
const STEPS_DIR = path.join(PROBES, 'host-spike', 'steps');
const IPC_PROBE = path.join(PROBES, 'ipc', 'ipc-probe.mjs');
const RECORDS = 'specs/krate-demo/probes/records';
const MEDIA = 'F:/tmp/krate-demo-probes';
const SESSIONS = {
  A: { file: 'l1-window-roundtrip.json', seed: true },
  B: { file: 'l1-dedicated-opening.json', seed: false },
  C: { file: 'l1-window-stdio.json', seed: true },
};
// FR-031 checks 3 and 4: the capture label prefix of each controlled image pair and the rects-profundum.json control.
const IMAGE_PAIRS = [
  { check: 3, control: 'VoiceMode', prefix: 'voicemode' },
  { check: 3, control: 'MacroWeight', prefix: 'macroweight' },
  { check: 3, control: 'MorphPosition slider', prefix: 'morphposition' },
  { check: 4, control: 'MorphPosition read-out', prefix: 'morphposition' },
];

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex');
const slug = (name) => name.toLowerCase().replace(/[^a-z0-9]+/g, '-');
const isYes = (answer) => /^y(es)?$/i.test(String(answer).trim());
const errorRecord = (err) => ({ name: err.name, message: err.message, code: err.code, data: err.data });
const mediaFile = (full) => {
  const data = fs.readFileSync(full);
  return { path: full, size: data.length, sha256: sha256(data) };
};
const pngAnswerQuestion = (question, png) => `Open ${png}. ${question} [y/n] `;

class R2Stop extends Error {}

async function loadModules() {
  const imp = (rel) => import(pathToFileURL(path.join(PROBES, ...rel.split('/'))).href);
  const [driver, launchEnv, image, imagePair, rect, png] = await Promise.all([
    imp('driver/probe-driver.mjs'), imp('driver/launch-env.mjs'), imp('analysis/image.mjs'),
    imp('analysis/image-pair.mjs'), imp('analysis/rect.mjs'), imp('analysis/png.mjs'),
  ]);
  return { driver, launchEnv, image, imagePair, rect, png };
}

// Every step file, validated with allowPause: true (G4), with the mode and the seed this lane needs.
function loadStepFiles(mods) {
  const out = {};
  for (const [name, s] of Object.entries(SESSIONS)) {
    const file = path.join(STEPS_DIR, s.file);
    const json = JSON.parse(fs.readFileSync(file, 'utf8'));
    mods.driver.validateSteps(json, { allowPause: true });
    if (json.mode !== 'window') throw new Error(`${s.file}: mode ${json.mode}, L1 needs window`);
    if (Boolean(json.seedUpdateCheck) !== s.seed) throw new Error(`${s.file}: seedUpdateCheck must be ${s.seed}`);
    out[name] = { ...s, path: file, json };
  }
  return out;
}

function loadRects(mods) {
  const rects = JSON.parse(fs.readFileSync(path.join(STEPS_DIR, 'rects-profundum.json'), 'utf8'));
  for (const c of rects.controls) {
    const r = mods.rect.clientRect({ chain: c.chain, size: c.size, zoom: rects.zoom, scale: rects.scale });
    if (r.x !== c.rect.x || r.y !== c.rect.y || r.w !== c.rect.w || r.h !== c.rect.h) {
      throw new Error(`rects-profundum.json: ${c.control} rect does not match its chain (${r.arithmetic})`);
    }
  }
  return rects;
}

function printPlan(steps, presence) {
  console.log([
    'Lane L1: window round trip on Profundum (about 5 min). NEVER open the preset browser (plan §6).',
    'Keep the machine free and the pointer off the editor until asked. Do not run tools/clean-test-output.js',
    `during the phase: the media under ${MEDIA} would be lost (plan R8).`,
    `  1. FR-013 listings of the protected folders and the Krate module processes, before.`,
    `  2. Session A: ${steps.A.file} (seeded APPDATA). One capture is shown first: "Does this image show the`,
    '     editor?" (plan R2; "no" stops the lane). Then the capture pairs, the check-4 question, one MacroWeight',
    '     drag when asked, content_scale 1.0 then 2.0, and closing the editor when asked.',
    `  3. Session B: ${steps.B.file} (fresh, unseeded APPDATA): "Is an update banner visible in this capture?"`,
    `  4. Session C: ipc-probe.mjs --mode stdout --window (${steps.C.file}): "Did a console window appear?"`,
    '  5. FR-013 listings after; records under specs/krate-demo/probes/records/ (P1-04, P1-06, P1-10, P1-12,',
    '     P1-13, P1-21, P1-23) and specs/krate-demo-phase1/evidence/records/l1.md.',
    ...Object.entries(presence).map(([what, p]) => `  ${p.exists ? 'present' : 'MISSING'}: ${what} ${p.path}`),
  ].join('\n'));
}

// The capture and WAV directories the step file names: the spike writes into them.
function ensureMediaDirs(stepsJson) {
  for (const step of stepsJson.steps) {
    for (const key of ['path', 'wavPath']) {
      const v = step.params?.[key];
      if (typeof v === 'string' && v.startsWith(`${MEDIA}/`)) fs.mkdirSync(path.dirname(v), { recursive: true });
    }
  }
}

// launchSpike (probe-driver.mjs) makes its own launch env, so the spike is started here with the one withLaunchEnv
// made: the same arguments and ready handshake as launchSpike.
async function startSpike(driver, { exe, stepsJson, launch, recordDir, readyTimeoutMs = 10_000 }) {
  fs.mkdirSync(recordDir, { recursive: true });
  const modulePath = path.resolve(repoRoot, stepsJson.module);
  const logPath = path.join(recordDir, 'spike-log.jsonl');
  const args = ['--module', modulePath];
  if (stepsJson.uid) args.push('--uid', stepsJson.uid);
  args.push('--mode', stepsJson.mode, '--transport', 'stdio', '--log', logPath, '--stdout-guard', 'on',
    '--probe-version', '1');
  const child = spawn(exe, args, { stdio: 'pipe', windowsHide: true, env: launch.env });
  child.stderr.pipe(fs.createWriteStream(path.join(recordDir, 'spike-stderr.txt')));
  const kill = () => { if (child.exitCode === null && child.signalCode === null) child.kill(); };
  const stray = { bytes: 0 };
  let resolveReady;
  let rejectReady;
  const readyPromise = new Promise((resolve, reject) => { resolveReady = resolve; rejectReady = reject; });
  const client = new driver.RpcClient(child.stdout, child.stdin, {
    onStray: (bytes) => { stray.bytes += bytes.length; },
    onTimeout: kill,
    onNotification: (msg) => { if (msg.method === 'ready') resolveReady(msg.params); },
  });
  const onExit = (code) => rejectReady(new Error(`spike exited with code ${code} before ready`));
  child.once('exit', onExit);
  child.once('error', rejectReady);
  const timer = setTimeout(() => {
    kill();
    rejectReady(new driver.TimeoutError(`timeout after ${readyTimeoutMs} ms waiting for ready`));
  }, readyTimeoutMs);
  try {
    const ready = await readyPromise;
    return { client, child, kill, ready, args, modulePath, logPath, stray };
  } catch (err) {
    client.close();
    throw err;
  } finally {
    clearTimeout(timer);
    child.off('exit', onExit);
  }
}

// One spike session inside withLaunchEnv: runSteps with the lane's prompt; on a failure the spike is asked to stop
// (so it lists and deletes its APPDATA itself), and killed if it does not exit.
async function runSession(mods, { stepsJson, seed, recordDir, prompt }) {
  ensureMediaDirs(stepsJson);
  const env = await withLaunchEnv({ plugin: stepsJson.plugin, seed }, async (launch) => {
    const spawned = await startSpike(mods.driver, { exe: spikeExe(), stepsJson, launch, recordDir });
    const exited = new Promise((resolve) => spawned.child.once('exit', (code, signal) => resolve({ code, signal })));
    const driverLog = fs.createWriteStream(path.join(recordDir, 'driver-log.jsonl'));
    const log = (entry) => driverLog.write(`${JSON.stringify({ t: Date.now(), ...entry })}\n`);
    const run = { args: spawned.args, ready: spawned.ready, logPath: spawned.logPath, ok: false };
    try {
      const { vars, records } = await mods.driver.runSteps(stepsJson, {
        client: spawned.client,
        prompt: (text) => prompt(text, spawned.client),
        log,
        modulePath: spawned.modulePath,
        appData: launch.appData,
      });
      run.vars = vars;
      run.records = records;
      const exit = await Promise.race([exited, sleep(30_000).then(() => null)]);
      if (exit === null) throw new mods.driver.TimeoutError('the spike did not exit within 30 s after stop');
      run.exitCode = exit.code;
      run.ok = exit.code === 0;
    } catch (err) {
      run.error = errorRecord(err);
      run.r2Stop = err instanceof R2Stop;
      if (spawned.child.exitCode === null) {
        try {
          run.stopAfterError = await spawned.client.call('stop', {}, { timeoutMs: 20_000 });
        } catch (stopErr) {
          run.stopAfterErrorFailed = errorRecord(stopErr);
        }
        const exit = await Promise.race([exited, sleep(10_000).then(() => null)]);
        if (exit === null) {
          spawned.kill();
          run.killed = true;
        }
      }
      run.exitCode = spawned.child.exitCode;
    } finally {
      spawned.client.close();
      run.strayStdoutBytes = spawned.stray.bytes;
      await new Promise((resolve) => driverLog.end(resolve));
    }
    return run;
  });
  const run = env.result;
  const stop = run.records?.find((r) => r.method === 'stop')?.result ?? run.stopAfterError;
  return {
    ...run,
    seed: { path: env.launch.seedPath, content: env.launch.seedContent, sha256: env.launch.seedSha256 },
    // Plan §3.4: 1 before (withLaunchEnv), 2 before stop (the snapshot step), 3 the stop reply's listing.
    readings: { 1: env.reading1, 2: run.vars?.appdataBeforeStop ?? 'absent: no snapshot', 3: stop?.appDataListing ?? 'absent: no stop reply' },
    probeRoot: { removedBySpike: env.removedBySpike, deletedByLauncher: env.deletedByLauncher, leftInPlace: env.leftInPlace },
  };
}

const listingRow = (reading3, plugin, name) => {
  if (!Array.isArray(reading3)) return 'absent: no reading 3';
  const rel = `Krate Audio/${plugin}/${name}`;
  return reading3.find((f) => String(f.relPath).replace(/\\/g, '/') === rel) ?? 'absent';
};

const readLog = (file) => (fs.existsSync(file)
  ? fs.readFileSync(file, 'utf8').split(/\r?\n/).filter(Boolean).map((line) => {
    try { return JSON.parse(line); } catch { return { unparsed: line }; }
  })
  : []);

function capturesByLabel(run) {
  const out = {};
  for (const r of run.records ?? []) if (r.method === 'capture') out[r.result.label] = r.result;
  return out;
}

function writePng(mods, img, file) {
  const data = mods.png.encodePng(img.rgba, img.w, img.h);
  if (file.startsWith(MEDIA)) {
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, data);
    return { path: file, size: data.length, sha256: sha256(data) };
  }
  const full = writeRecord(file, data);
  return { path: path.relative(repoRoot, full).replace(/\\/g, '/'), size: data.length, sha256: sha256(data) };
}

// Session A's prompt: the plan R2 question on one capture before the first pause, then each pause on readline.
function sessionAPrompt(mods, state) {
  return async (text, client) => {
    if (!state.r2) {
      state.r2 = { asked: true };
      const bmp = `${MEDIA}/P1-04/r2-check.bmp`;
      try {
        state.r2.capture = await client.call('capture', { path: bmp, label: 'r2-check' });
      } catch (err) {
        state.r2.captureError = errorRecord(err);
        throw new R2Stop(`plan R2: the first capture failed (${err.message}); the R2 fallback is needed`);
      }
      state.r2.png = writePng(mods, mods.image.readBmp(fs.readFileSync(bmp)), `${MEDIA}/P1-04/r2-check.png`);
      state.r2.answer = await ask(pngAnswerQuestion(
        'Does this image show the editor? (keep the pointer off the editor)', state.r2.png.path));
      if (!isYes(state.r2.answer)) throw new R2Stop('plan R2: the user answered that the capture does not show the editor');
    }
    return ask(`${text} `);
  };
}

function analyseImagePairs(mods, rects, caps) {
  const out = [];
  for (const pair of IMAGE_PAIRS) {
    const c = rects.controls.find((x) => x.control === pair.control);
    const labels = ['nc1', 'nc2', 'after'].map((w) => `${pair.prefix}-${w}`);
    const entry = { check: pair.check, control: pair.control, id: c.id, labels };
    try {
      const shots = labels.map((l) => {
        if (!caps[l]) throw new Error(`no capture ${l}`);
        return caps[l];
      });
      const r = mods.rect.clientRect({ chain: c.chain, size: c.size, zoom: rects.zoom, scale: shots[2].contentScale });
      const imgs = shots.map((s) => mods.image.readBmp(fs.readFileSync(s.path)));
      entry.rect = r;
      entry.captures = shots.map((s) => ({ label: s.label, width: s.width, height: s.height, contentScale: s.contentScale, sha256: s.sha256 }));
      entry.judgement = mods.imagePair.judgeImagePair(imgs[0], imgs[1], imgs[2], r);
      entry.crops = imgs.map((img, i) => writePng(mods, mods.image.crop(img, r),
        `${RECORDS}/P1-04/${slug(pair.control)}-${['nc1', 'nc2', 'after'][i]}.png`));
    } catch (err) {
      entry.error = errorRecord(err);
    }
    out.push(entry);
  }
  return out;
}

// Rect diffs between two named captures for the given controls (P1-10 and P1-12 UI parts); no no-change control pair.
function rectDiffs(mods, rects, caps, steps, controls) {
  const imgs = {};
  const img = (label) => {
    if (!caps[label]) throw new Error(`no capture ${label}`);
    imgs[label] ??= mods.image.readBmp(fs.readFileSync(caps[label].path));
    return imgs[label];
  };
  return steps.map(([a, b]) => {
    const row = { from: a, to: b, counts: {} };
    try {
      for (const name of controls) {
        const c = rects.controls.find((x) => x.control === name);
        const r = mods.rect.clientRect({ chain: c.chain, size: c.size, zoom: rects.zoom, scale: caps[b]?.contentScale ?? 1 });
        row.counts[name] = mods.imagePair.countDiff(img(a), img(b), r);
      }
    } catch (err) {
      row.error = errorRecord(err);
    }
    return row;
  });
}

// FR-031 check 5 from the spike log: the handler calls between the last preset load and the first content_scale
// call are the user's drag; gesture calls anywhere else would be host-originated.
function gestureFromLog(lines) {
  const lastPreset = lines.map((l) => l.event).lastIndexOf('load_preset');
  const firstScale = lines.findIndex((l) => l.event === 'content_scale');
  const inWindow = (i) => i > lastPreset && (firstScale < 0 || i < firstScale);
  const GESTURE = ['beginEdit', 'performEdit', 'endEdit'];
  const handler = lines.map((l, i) => ({ ...l, i })).filter((l) => l.event === 'handler' && GESTURE.includes(l.call));
  const drag = handler.filter((l) => inWindow(l.i));
  const forwarded = lines.filter((l, i) => inWindow(i) && l.event === 'perform_edit_forwarded');
  return {
    window: { afterLogLine: lastPreset, beforeLogLine: firstScale },
    sequence: drag.map((l) => ({ call: l.call, id: l.id, value: l.value, thread: l.thread, ns: l.ns })),
    performEditsForwarded: drag.filter((l) => l.call === 'performEdit').map((l) => ({
      id: l.id, value: l.value, forwarded: forwarded.some((f) => f.id === l.id && f.value === l.value && f.queued === true),
    })),
    outsideDrag: handler.filter((l) => !inWindow(l.i)).map((l) => ({ call: l.call, id: l.id, thread: l.thread, ns: l.ns })),
  };
}

// FR-044: the zoom step the editor started at. enableZoom applies loadEditorZoomStep (krate_vst3_editor.h:47), which
// reads <APPDATA>\Krate Audio\<plugin>\ui_state.json (editor_zoom_store.cpp:34-38, preset_paths.cpp:57-59) and returns
// step 0, factor 1.0 of kEditorZoomSteps (editor_zoom.h:28), when the file is absent (editor_zoom_store.cpp:66-73).
// The redirected APPDATA's reading 1, taken before the spike started, tells which case held.
function startingZoomStep(uiStateReading1) {
  if (uiStateReading1 === 'absent') {
    return { step: 0, factor: 1.0, percent: 100, uiStateBeforeOpen: 'absent',
      rule: 'ui_state.json absent before the editor opened -> loadEditorZoomStep returns 0 (editor_zoom_store.cpp:66-73)' };
  }
  return { step: null, uiStateBeforeOpen: uiStateReading1 ?? 'no reading 1',
    rule: 'ui_state.json present before the editor opened: its zoom_percent decides (editor_zoom_store.cpp:69-73)' };
}

function realUiState(listing) {
  const root = listing.find((r) => r.kind === 'appdata');
  if (!root || root.absent) return 'absent';
  return root.files.find((f) => f.path === 'Profundum/ui_state.json') ?? 'absent';
}

async function sessionA(mods, steps, rects, lane) {
  const state = {};
  const run = await runSession(mods, {
    stepsJson: steps.A.json, seed: true, recordDir: `${MEDIA}/L1/session-a`, prompt: sessionAPrompt(mods, state),
  });
  const result = { session: 'A', stepFile: steps.A.file, command: lane.command, ok: run.ok, error: run.error,
    r2: state.r2 ?? { asked: false }, r2FallbackNeeded: Boolean(run.r2Stop) };
  if (run.r2Stop || !run.records) {
    writeRecord(`${RECORDS}/P1-04/l1-window.json`, { ...result, run: { args: run.args, exitCode: run.exitCode } });
    return { ...result, run };
  }
  const caps = capturesByLabel(run);
  const plugin = steps.A.json.plugin;
  const logLines = readLog(run.logPath);
  const pairs = analyseImagePairs(mods, rects, caps);
  const text = run.vars.morphPositionText?.text;
  const readOut = pairs.find((p) => p.check === 4);
  const check4Answer = readOut?.crops
    ? await ask(pngAnswerQuestion(`Does the crop show '${text}'?`, readOut.crops[2].path))
    : 'not asked: no read-out crop';
  const seedAfter = listingRow(run.readings[3], plugin, 'update_state.json');
  // FR-046 / SC-034: the seed's path, content and SHA-256 before (as written) and after (the stop reply's listing).
  const seed = mods.launchEnv.seedEvidence(
    { seedPath: run.seed.path, seedContent: run.seed.content, seedSha256: run.seed.sha256 }, run.readings[3], plugin);
  const classInfo = run.records.find((r) => r.method === 'load')?.result?.classInfo ?? null;

  writeRecord(`${RECORDS}/P1-04/l1-window.json`, {
    ...result,
    seed,
    order: run.records.map((r) => (r.kind === 'call' ? r.method : r.kind)),
    captures: Object.values(caps).map((c) => ({ label: c.label, width: c.width, height: c.height, contentScale: c.contentScale, ...mediaFile(c.path) })),
    imagePairs: pairs,
    check4: { paramString: run.vars.morphPositionText ?? null, text, userAnswer: check4Answer },
    check1Readback: { afterCloseReadback: run.vars.afterCloseReadback ?? null, afterCloseMacroWeight: run.vars.afterCloseMacroWeight ?? null },
    spikeLog: fs.existsSync(run.logPath) ? mediaFile(run.logPath) : 'absent',
    strayStdoutBytes: run.strayStdoutBytes,
    exitCode: run.exitCode,
  });
  writeRecord(`${RECORDS}/P1-06/l1-gesture.json`, {
    session: 'A', command: lane.command, userAnswer: run.vars.dragDone ?? null, ...gestureFromLog(logLines),
  });
  writeRecord(`${RECORDS}/P1-10/l1-ui.json`, {
    session: 'A', command: lane.command,
    presetBedrock: run.vars.presetBedrock ?? null, presetMorphSpan: run.vars.presetMorphSpan ?? null,
    captures: ['preset-bedrock', 'preset-morph-span'].map((l) => (caps[l]
      ? { label: l, png: writePng(mods, mods.image.readBmp(fs.readFileSync(caps[l].path)), `${MEDIA}/P1-10/${l}.png`) }
      : { label: l, missing: true })),
    rectDiffs: rectDiffs(mods, rects, caps, [['edittarget-a', 'preset-bedrock'], ['preset-bedrock', 'preset-morph-span']],
      rects.controls.map((c) => c.control)),
  });
  writeRecord(`${RECORDS}/P1-12/l1-ui.json`, {
    session: 'A', command: lane.command,
    rectDiffs: rectDiffs(mods, rects, caps,
      [['morphposition-after', 'edittarget-b'], ['edittarget-b', 'edittarget-a'], ['morphposition-after', 'edittarget-a']],
      ['MorphEditTarget']),
    note: 'no no-change control pair precedes the 1001 changes in l1-window-roundtrip.json',
    crops: ['edittarget-b', 'edittarget-a'].filter((l) => caps[l]).map((l) => {
      const c = rects.controls.find((x) => x.control === 'MorphEditTarget');
      const r = mods.rect.clientRect({ chain: c.chain, size: c.size, zoom: rects.zoom, scale: caps[l].contentScale });
      return { label: l, png: writePng(mods, mods.image.crop(mods.image.readBmp(fs.readFileSync(caps[l].path)), r), `${RECORDS}/P1-12/${l}.png`) };
    }),
  });
  writeRecord(`${RECORDS}/P1-13/l1-ui.json`, {
    session: 'A', command: lane.command,
    editorOpen: run.vars.editor ?? null, windowInfo: run.vars.window ?? null,
    startingZoomStep: startingZoomStep(run.readings[1]?.uiState),
    // FR-044: the window's client size and monitor scale right before the content_scale calls (the baseline of
    // their sizeBefore), and every scale the window offered (content_scale_offered, never forwarded, FR-047).
    windowBeforeScale: run.vars.windowBeforeScale ?? null,
    contentScaleOffered: logLines.filter((l) => l.event === 'content_scale_offered'),
    scaleCalls: { scale1: run.vars.scale1 ?? null, scale2: run.vars.scale2 ?? null,
      log: logLines.filter((l) => l.event === 'content_scale' || l.event === 'content_scale_offered') },
    capturesContentScale: Object.values(caps).map((c) => ({ label: c.label, contentScale: c.contentScale, width: c.width, height: c.height })),
    redirectedUiState: { reading1: run.readings[1]?.uiState, reading2: run.readings[2]?.uiState, reading3: listingRow(run.readings[3], plugin, 'ui_state.json') },
    realUiState: 'before and after the lane: P1-13/l1-real-ui-state.json',
  });
  return {
    ...result, run, classInfo, seed,
    seedEvidence: { seed: run.seed, reading1: run.readings[1]?.updateState, reading3: seedAfter,
      equal: typeof seedAfter === 'object' && seedAfter.sha256 === run.readings[1]?.updateState?.sha256 },
    readings: run.readings, probeRoot: run.probeRoot,
    verdicts: pairs.map((p) => ({ check: p.check, control: p.control, verdict: p.judgement?.verdict ?? 'error', counts: p.judgement })),
    check4Answer, text,
  };
}

async function sessionB(mods, steps, lane) {
  const run = await runSession(mods, {
    stepsJson: steps.B.json, seed: false, recordDir: `${MEDIA}/L1/session-b`, prompt: (text) => ask(`${text} `),
  });
  const plugin = steps.B.json.plugin;
  const cap = capturesByLabel(run)['dedicated-opening'];
  let png = null;
  let banner = 'not asked: no capture';
  if (cap) {
    png = writePng(mods, mods.image.readBmp(fs.readFileSync(cap.path)), `${MEDIA}/P1-23/opening.png`);
    banner = await ask(pngAnswerQuestion('Is an update banner visible in this capture?', png.path));
  }
  const updateLines = readLog(run.logPath).filter((l) => /update_state|update_check|updatecheck/i.test(JSON.stringify(l)));
  const reading2 = run.readings[2]?.updateState ?? 'absent: no reading 2';
  const reading3 = listingRow(run.readings[3], plugin, 'update_state.json');
  const record = {
    session: 'B', stepFile: steps.B.file, command: lane.command, ok: run.ok, error: run.error, exitCode: run.exitCode,
    seeded: false,
    classInfo: run.records?.find((r) => r.method === 'load')?.result?.classInfo ?? null,
    checkStarted: { reading2UpdateState: reading2, reading3UpdateState: reading3, logLines: updateLines,
      updateStateAppeared: typeof reading2 === 'object' || typeof reading3 === 'object' },
    capture: cap ? { ...mediaFile(cap.path), contentScale: cap.contentScale, width: cap.width, height: cap.height, png } : null,
    bannerAnswer: banner,
    readings: run.readings, probeRoot: run.probeRoot,
    suppressionRoute: 'the seeded update_state.json of FR-046 (launch-env.mjs seedUpdateState)',
  };
  writeRecord(`${RECORDS}/P1-23/l1-dedicated-opening.json`, record);
  return record;
}

async function sessionC(steps, lane) {
  const recordDir = path.join(repoRoot, RECORDS, 'P1-21', 'l1-window');
  const args = [IPC_PROBE, '--mode', 'stdout', '--window', '--allow-window', '--record', recordDir];
  const outFile = `${MEDIA}/P1-21/l1-ipc-probe-output.txt`;
  fs.mkdirSync(path.dirname(outFile), { recursive: true });
  console.log('Session C: watch the screen while it runs (about 70 s): does a console window appear?');
  const out = fs.createWriteStream(outFile);
  const code = await new Promise((resolve) => {
    const child = spawn(process.execPath, args, {
      cwd: repoRoot, stdio: ['ignore', 'pipe', 'pipe'], env: { ...process.env, KRATE_DEMO_SPIKE_EXE: spikeExe() },
    });
    for (const s of [child.stdout, child.stderr]) {
      s.on('data', (d) => { out.write(d); process.stdout.write(d); });
    }
    child.once('error', (err) => { out.write(`spawn error: ${err.message}\n`); resolve(null); });
    child.once('exit', (c) => resolve(c));
  });
  await new Promise((resolve) => out.end(resolve));
  const consoleAnswer = await ask('Did a console window appear? [y/n] ');
  // ipc-probe.mjs writes the session's redirected APPDATA and, for this seeded step file, the seed evidence
  // (FR-046 / SC-034: path, content, SHA-256 before and after) into ipc-stdout-window.json.
  const probeFile = path.join(recordDir, 'ipc-stdout-window.json');
  const probeRecord = fs.existsSync(probeFile) ? JSON.parse(fs.readFileSync(probeFile, 'utf8')) : null;
  const record = {
    session: 'C', stepFile: steps.C.file, command: lane.command,
    ipcProbeCommand: ['node', ...args].join(' '),
    exitCode: code, output: mediaFile(outFile), consoleWindowAnswer: consoleAnswer,
    appData: probeRecord?.session?.appData ?? 'absent: no ipc-stdout-window.json',
    seed: probeRecord?.session?.result?.seed ?? 'absent: no seed evidence in ipc-stdout-window.json',
    recordDirFiles: fs.existsSync(recordDir) ? fs.readdirSync(recordDir) : [],
  };
  writeRecord(`${RECORDS}/P1-21/l1-window.json`, record);
  return record;
}

const seedLine = (s) => (s && typeof s === 'object'
  ? `path ${s.path}; content ${s.content}; SHA-256 before ${s.sha256Before}, after ${s.sha256After}: ${s.equal ? 'equal' : 'NOT equal'}`
  : (s ?? '-'));

const envLine = (e) => (e
  ? `commit SHA: ${e.commitSha}${e.uncommittedChanges ? ' (uncommitted changes on top of it)' : ''}; `
    + `module: ${e.module.path} (binary ${e.module.binary}, ${e.module.size} bytes, mtime ${e.module.mtime}, SHA-256 ${e.module.sha256}); `
    + `class ID: ${e.classId}; plugin version: ${e.pluginVersion}; `
    + `Windows build: ${e.windowsBuild?.osRelease} (${e.windowsBuild?.ver}); `
    + `tools: node ${e.tools.node}, ${e.tools.spikeExe.path} (${e.tools.spikeExe.size} bytes, mtime ${e.tools.spikeExe.mtime})`
  : '-');

function laneMarkdown(lane) {
  const a = lane.sessions.A;
  const b = lane.sessions.B;
  const c = lane.sessions.C;
  const rows = (a?.verdicts ?? []).map((v) =>
    `| ${v.check} | ${v.control} | ${v.verdict} | ${v.counts?.noChangeCount ?? '-'} | ${v.counts?.changeCount ?? '-'} |`);
  return [
    '# Lane L1: window round trip',
    '',
    `- Command: \`${lane.command}\``,
    `- Started: ${lane.startedAt}; finished: ${lane.finishedAt}`,
    `- FR-013 listings: ${lane.listingOutcome ?? 'not taken'} (\`specs/krate-demo-phase1/evidence/records/l1-listings.json\`)`,
    lane.error ? `- Lane error: ${lane.error.message}` : '- Lane error: none',
    `- Environment (FR-006, \`specs/krate-demo-phase1/evidence/records/l1-env.json\`): ${envLine(lane.env)}`
      + `; missing: ${lane.envMissing?.length ? lane.envMissing.join(', ') : 'none'}`,
    '',
    '## Session A (`l1-window-roundtrip.json`, seeded)',
    '',
    `- Ran: ${a ? (a.ok ? 'ok' : `failed (${a.error?.message ?? 'see record'})`) : 'not run'}`,
    `- Plan R2 ("Does this image show the editor?"): ${a?.r2?.answer ?? 'not asked'}; fallback needed: ${a?.r2FallbackNeeded ? 'yes' : 'no'}`,
    '',
    '| Check | Control | Verdict | No-change pair | Change pair |',
    '|---|---|---|---|---|',
    ...rows,
    '',
    `- Check 4 text: '${a?.text ?? '-'}'; the user's answer "Does the crop show it?": ${a?.check4Answer ?? '-'}`,
    `- Seed (FR-046, SC-034; \`P1-04/l1-window.json\` \`seed\`): ${seedLine(a?.seed)}`,
    '- Records: `P1-04/l1-window.json`, `P1-06/l1-gesture.json`, `P1-10/l1-ui.json`, `P1-12/l1-ui.json`, `P1-13/l1-ui.json`',
    '',
    '## Session B (`l1-dedicated-opening.json`, unseeded)',
    '',
    `- Ran: ${b ? (b.ok ? 'ok' : `failed (${b.error?.message ?? 'see record'})`) : 'not run'}`,
    `- update_state.json appeared: ${b ? (b.checkStarted.updateStateAppeared ? 'yes' : 'no') : '-'}; banner answer: ${b?.bannerAnswer ?? '-'}`,
    '- Record: `P1-23/l1-dedicated-opening.json`',
    '',
    '## Session C (`ipc-probe.mjs --mode stdout --window`)',
    '',
    `- Exit code: ${c ? c.exitCode : 'not run'}; console window answer: ${c?.consoleWindowAnswer ?? '-'}`,
    `- Redirected APPDATA: ${c?.appData ?? '-'}`,
    `- Seed (FR-046, SC-034; \`P1-21/l1-window.json\` \`seed\`): ${seedLine(c?.seed)}`,
    '- Record: `P1-21/l1-window.json`',
    '',
  ].join('\n');
}

async function main(argv) {
  const { dryRun } = parseLaneArgs(argv);
  const mods = await loadModules();
  const steps = loadStepFiles(mods);
  const rects = loadRects(mods);
  const presence = {
    'spike exe': { path: spikeExe() },
    'Profundum bundle': { path: path.resolve(repoRoot, steps.A.json.module) },
    'ipc-probe.mjs': { path: IPC_PROBE },
  };
  for (const p of Object.values(presence)) p.exists = fs.existsSync(p.path);
  printPlan(steps, presence);
  if (dryRun) {
    console.log('Dry run: modules imported, step files and rects validated; nothing spawned.');
    return 0;
  }
  if (Object.values(presence).some((p) => !p.exists)) {
    console.log('A path the lane needs is missing (above): the lane stops here.');
    return 1;
  }
  await confirmOrExit('Run lane L1 now?');

  const lane = { command: ['node', ...process.argv.slice(1)].join(' '), startedAt: new Date().toISOString(), sessions: {} };
  // FR-006: taken before the sessions, so the module and spike facts are those of this run; the class ID and the
  // plugin version are filled in from session A's (else B's) load reply.
  lane.env = envRecord({ modulePath: presence['Profundum bundle'].path, classInfo: null, spike: spikeExe() });
  lane.before = await listingsBefore();
  try {
    lane.sessions.A = await sessionA(mods, steps, rects, lane);
    if (!lane.sessions.A.r2FallbackNeeded) {
      lane.sessions.B = await sessionB(mods, steps, lane);
      lane.sessions.C = await sessionC(steps, lane);
    }
  } catch (err) {
    lane.error = errorRecord(err);
    console.error(`Lane L1 failed: ${err.message}`);
  } finally {
    const after = await listingsAfter(lane.before);
    lane.listingOutcome = after.outcome;
    lane.finishedAt = new Date().toISOString();
    const classInfo = lane.sessions.A?.classInfo ?? lane.sessions.B?.classInfo ?? null;
    lane.env.classId = classInfo?.cid ?? null;
    lane.env.pluginVersion = classInfo?.version ?? null;
    lane.env.classInfoSource = classInfo ? 'the spike\'s load reply (IPluginFactory class info)' : null;
    lane.envMissing = missingEnvFields(lane.env);
    writeRecord('specs/krate-demo-phase1/evidence/records/l1-env.json', {
      command: lane.command, startedAt: lane.startedAt, finishedAt: lane.finishedAt, env: lane.env, missing: lane.envMissing,
    });
    writeRecord('specs/krate-demo-phase1/evidence/records/l1-listings.json', {
      before: lane.before, after, outcome: after.outcome,
    });
    // FR-044: the real ui_state.json before and after the lane, which must be unchanged (P1-13, SC-021).
    const ui = { before: realUiState(lane.before.listings), after: realUiState(after.listings) };
    ui.unchanged = JSON.stringify(ui.before) === JSON.stringify(ui.after);
    writeRecord(`${RECORDS}/P1-13/l1-real-ui-state.json`, { command: lane.command, ...ui });
    writeRecord('specs/krate-demo-phase1/evidence/records/l1.md', laneMarkdown(lane));
  }
  const a = lane.sessions.A;
  if (a?.r2FallbackNeeded) {
    console.log('Plan R2: the capture does not show the editor. The Windows Graphics Capture fallback is needed before L1 is re-run.');
  }
  const ok = !lane.error && a?.ok && lane.sessions.B?.ok && lane.sessions.C?.exitCode === 0 && lane.listingOutcome === 'identical';
  console.log(`Lane L1: ${ok ? 'done' : 'NOT clean'}; records in specs/krate-demo-phase1/evidence/records/l1.md`);
  return ok ? 0 : 1;
}

if (require.main === module) {
  main(process.argv.slice(2)).then((code) => { process.exitCode = code; }, (err) => {
    console.error(err.stack ?? err.message);
    process.exitCode = 2;
  });
}

module.exports = { main };
