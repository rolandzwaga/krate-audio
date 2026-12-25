// lane-c14.mjs -- lane C14 of Krate Demo Phase 14: both approaches on the Profundum reference file, with the user's voice
// files (specs/krate-demo-phase14 tasks.md T044; plan §10.3, binding; spec "Lanes" row C14 and its five steps, SC-017,
// SC-018, DS12). Lane code: never a gate, never shipped. Run by the main loop only, on the user's prepared desktop, after
// lane U14, the commit of the corrected list and lane B14 for that commit; no agent runs it. Modelled on
// specs/krate-demo-phase10/evidence/lane-c10.mjs. Builds and installs nothing, asks nothing, reads no stdin, opens no
// socket, synthesises no input. The user's voice folder is only listed and read.
//
// CLI: node specs/krate-demo-phase14/evidence/lane-c14.mjs        (no arguments)
//
// What the user does first: unlocks the desktop and leaves it; turns Windows notifications off; has FFmpeg on PATH or in
// KRATE_DEMO_FFMPEG; still has the voice folder of lane U14.
//
// Preconditions, in this order; a failed one ends the lane with exit 2 naming the cause, before anything is launched or
// written:
//   1. those of lane C10: Windows and an unlocked desktop (notification state neither QUNS_NOT_PRESENT nor unknown);
//      busyMachine() null; FFmpeg found by the application's locateTools; the binaries' lane passed for HEAD
//      (requireLaneB14ForHead); the reference demo.json (schemaVersion 1) and run-configuration.json (through
//      readRunConfiguration), the sidecar, the bundle, the host and apps/krate-demo/node_modules present; the reference
//      run configuration holds the update-state seed of lane C9 member for member;
//   2. lane U14's record passed; the sidecar equals its committed version, and its list has the recorded hash; the voice
//      folder holds exactly the recorded files, by name and by SHA-256.
//
// Then the five steps of the spec's lane section. Every command is `node src/cli/main.ts ...` from apps/krate-demo:
//   1. the system listing before; in projects A and B: init, metadata, validate, export-pack;
//   2. project A, estimates first: run without voice files, import-voice, the fit; each segment marked
//      `needs_rerecording` recorded again with its own `run --segment`; the fit again;
//   3. project B, voice first: import-voice, run, import-voice, the fit;
//   4. project B: the second segment's voice replaced by a copy with 1000 ms of silence at its end (FFmpeg's apad filter,
//      https://ffmpeg.org/ffmpeg-filters.html#apad, `pad_dur`), imported, the fit;
//   5. comparison.json; the system listing after, and the comparison of both listings.
// A failed step ends its own project only; the other project and step 5 still run.
//
// Version first: every run record, execution log, voice record and pack catalog is read with the application's own reader
// (schemaVersion, then the schema). A refusal by one is a failed step, never a skipped check. The fits are what
// createNarrationImporter().fit returns for the project loadNarrationProject opens. Every comparison is this script's own
// arithmetic. A source's length is measured here: decoded to 16-bit PCM at its own rate, the samples counted.
//
// Checks (plan §10.3's table), each with its reason when it could not run, which counts as failed:
//   commands, fits.result, fits.overlap, duration.<narration id> (and duration.<narration id>.replacement), replace.fit,
//   replace.hashes, content.<segment id>, pack.list, listings (SC-017); comparison.complete (SC-018).
// A segment that needed no live hold has no content.<id> check; the number of recordings with live holds is recorded.
//
// Records: specs/krate-demo-phase14/evidence/records/lane-c14/ (replaced by each run that passes the preconditions):
//   comparison.json; fits/<project>-<n>.json; runs/<project>-<run>/run-record.json and <segment id>.execution-log.json;
//   voices/<project>-<n>/<narration id>.json; result.json; listing-before.json and listing-after.json (local,
//   .gitignore:112). No media file and not the voice folder's path. Projects, voice copies, packs and command logs stay
//   in F:/tmp/krate-demo-phase14/lane-c14/.
//
// Last line: `lane-c14: PASS <n>/<n> checks` or `lane-c14: FAIL <ids> (<k>/<n> checks passed)`.
// Exit codes: 0 every check passed; 1 a check failed; 2 usage or a failed precondition (nothing launched or written).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { performance } from 'node:perf_hooks';
import { pathToFileURL } from 'node:url';

import {
  bundleOf, busyMachine, compareListings, headCommit, listing, phaseBase, pronunciationHash, RECORDS_DIR, REPO_ROOT,
  requireLaneB14ForHead, SCRATCH_DIR, sha256File, U14_FOLDER_FILE, U14_RECORD, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase14/evidence/lane-c14.mjs';
const USAGE = `usage: node ${SCRIPT} (no arguments)`;
const OUT = `${RECORDS_DIR}/lane-c14`;
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');
const MAIN_TS = 'src/cli/main.ts';
const REFERENCE = 'apps/krate-demo/tests/fixtures/demo-files/profundum-reference';
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const C9_TAKES = 'specs/krate-demo-phase9/evidence/lane-c9-takes.json';

const WORK = `${SCRATCH_DIR}/lane-c14`;                  // cleared at the start; holds everything the lane writes locally
const LOG_DIR = `${WORK}/logs`;
const METADATA_TMP = `${WORK}/metadata-tmp`;             // TEMP and TMP of the two `metadata` commands, as in lane C10
const REPLACEMENT_DIR = `${WORK}/replacement-voice`;

const REPLACED_SEGMENT = 1;                              // the second segment: one before it, one after it
const ADDED_SILENCE_MS = 1000;
// The bars of SC-017.
const DURATION_BAR_MS = 10;
const CONTENT_BAR_MS = 1;
// Two starts differ, so a length read as end - start carries rounding far below one sample (1 / 48 ms).
const FLOAT_SLACK_MS = 1e-6;
// Hang guards, never timing bars.
const RUN_GUARD_MS = 30 * 60_000;
const COMMAND_GUARD_MS = 10 * 60_000;
const TOOL_GUARD_MS = 120_000;
const EXIT_CLOSE_GRACE_MS = 2000;

const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'];
const RESULTS = ['fits', 'needs_rerecording', 'does_not_fit'];
// The commands every lane has; the `run --segment` commands of step 2 come on top.
const PLANNED = {
  estimates_first: ['init', 'metadata', 'validate', 'export-pack', 'run', 'import-voice'],
  voice_first: ['init', 'metadata', 'validate', 'export-pack', 'import-voice-1', 'run', 'import-voice-2', 'import-voice-replacement'],
};

const abs = (p) => path.resolve(REPO_ROOT, p);
const slash = (p) => p.split(path.sep).join('/');
const errText = (err) => (err instanceof Error ? err.message : String(err));
const isObject = (v) => typeof v === 'object' && v !== null && !Array.isArray(v);
const sum = (numbers) => numbers.reduce((a, b) => a + b, 0);
const isMs = (v) => Number.isFinite(v) && v >= 0;

function listDir(dir) {
  try {
    return fs.readdirSync(dir);
  } catch {
    return [];
  }
}

// JSON with object keys sorted, for a member-for-member comparison.
function canonical(v) {
  if (Array.isArray(v)) return `[${v.map(canonical).join(',')}]`;
  if (isObject(v)) return `{${Object.keys(v).sort().map((k) => `${JSON.stringify(k)}:${canonical(v[k])}`).join(',')}}`;
  return JSON.stringify(v);
}

// ---- processes --------------------------------------------------------------------------------------------------------

// Runs `node src/cli/main.ts <args>` from apps/krate-demo, stdin closed at once, its output in a log under the scratch
// folder; resolves { code, error, timedOut, wallMs, log, tail }.
function runCommand(label, args, env, guardMs) {
  return new Promise((resolve) => {
    const log = `${LOG_DIR}/${label}.log`;
    const out = fs.createWriteStream(log);
    const t0 = performance.now();
    const child = spawn(process.execPath, [MAIN_TS, ...args], { cwd: APP_DIR, env, windowsHide: true, stdio: ['pipe', 'pipe', 'pipe'] });
    child.stdin.on('error', () => {});
    child.stdin.end();
    child.stdout.pipe(out, { end: false });
    child.stderr.pipe(out, { end: false });
    let timedOut = false;
    const guard = setTimeout(() => {
      timedOut = true;
      spawnSync('taskkill', ['/F', '/T', '/PID', String(child.pid)], { windowsHide: true, timeout: TOOL_GUARD_MS });
    }, guardMs);
    let done = false;
    const finish = (code, error) => {
      if (done) return;
      done = true;
      clearTimeout(guard);
      const wallMs = Math.round(performance.now() - t0);
      out.end(() => {
        const tail = fs.readFileSync(log, 'utf8').split(/\r?\n/).filter((l) => l.trim() !== '').slice(-20);
        resolve({ code, error, timedOut, wallMs, log, tail });
      });
    };
    child.once('error', (err) => finish(null, err.message));
    child.once('close', (code) => finish(code, null));
    // A grandchild that inherited a pipe must not hold the command open.
    child.once('exit', (code) => setTimeout(() => finish(code, null), EXIT_CLOSE_GRACE_MS).unref());
  });
}

function runTool(exe, args) {
  const r = spawnSync(exe, args, { windowsHide: true, timeout: TOOL_GUARD_MS, maxBuffer: 1 << 30 });
  if (r.error || r.status !== 0) {
    throw new Error(`${path.basename(exe)}: ${r.error?.message ?? `exit ${r.status}: ${r.stderr.toString('utf8').trim()}`}`);
  }
  return r.stdout;
}

// A source's length: its samples as 16-bit PCM at its own sample rate, counted (spec SC-017).
function measureSource(tools, file) {
  const probe = JSON.parse(runTool(tools.ffprobe, ['-v', 'error', '-protocol_whitelist', 'file,pipe', '-select_streams', 'a:0',
    '-show_entries', 'stream=sample_rate,channels', '-of', 'json', file]).toString('utf8'));
  const sampleRate = Number(probe.streams?.[0]?.sample_rate);
  const channels = probe.streams?.[0]?.channels;
  if (!(sampleRate > 0) || !(channels > 0)) throw new Error('ffprobe named no sample rate or no channel count');
  const pcm = runTool(tools.ffmpeg, ['-nostdin', '-v', 'error', '-protocol_whitelist', 'file,pipe', '-i', file, '-map', '0:a:0',
    '-c:a', 'pcm_s16le', '-f', 's16le', 'pipe:1']);
  const samples = pcm.length / (channels * 2);
  if (!Number.isInteger(samples) || samples === 0) throw new Error(`${pcm.length} bytes of decoded audio`);
  return { sampleRate, channels, samples, durationMs: (samples * 1000) / sampleRate };
}

// ---- the comparison (plan §10.3 "comparison.json") --------------------------------------------------------------------

// One approach's numbers. What was not measured is null, which comparisonProblems reports.
function approachOf(p, facts) {
  const first = p.fits[0] ?? null;
  const final = p.fits[p.finalFit] ?? null;
  const fitOf = (fit, id) => fit?.items.find((x) => x.kind === 'segment' && x.segmentId === id) ?? null;
  const freezeMs = (s) => (s === null ? null : sum(s.holds.map((h) => h.holdMs)));
  const segments = facts.map((f) => {
    const s = fitOf(final, f.segmentId);
    const s1 = fitOf(first, f.segmentId);
    const timing = p.recordings.findLast((r) => r.segmentId === f.segmentId)?.log.narrationTiming ?? null;
    const takes = p.takes.filter((t) => t.segmentId === f.segmentId);
    const brief = ({ run, attempt, category, reason }) => ({ run, attempt, category, reason });
    return {
      segmentId: f.segmentId,
      narrationSegmentId: f.narrationSegmentId,
      narrationMs: p.stored.get(f.narrationSegmentId)?.durationMs ?? null,
      roomMs: f.roomMs,                                  // the file's content and the gap after it (DS6)
      contentMs: s?.contentMs ?? null,                   // as recorded, live holds included
      timing: timing === null ? null : { source: timing.source, reason: timing.reason ?? null },
      holds: s === null || timing === null ? null : [
        ...timing.holds.map((h) => ({ kind: 'live', actionIndex: h.actionIndex, holdMs: h.holdMs })),
        ...s.holds.map((h) => ({ kind: 'freeze', marker: h.marker, atContentMs: h.atContentMs, holdMs: h.holdMs })),
      ],
      result: s?.result ?? null,
      missingMs: s?.missingMs ?? null,
      freezeMs: freezeMs(s),
      afterFirstRecording: { result: s1?.result ?? null, missingMs: s1?.missingMs ?? null, freezeMs: freezeMs(s1) },
      takes: takes.length,
      // A retry's category is that of the failed take it repeats.
      retries: takes.filter((t) => t.retry).map((t) => ({ ...brief(t), category: t.repeats?.category ?? null, reason: t.repeats?.reason ?? null })),
      failedTakes: takes.filter((t) => t.outcome !== 'completed').map((t) => ({ ...brief(t), outcome: t.outcome })),
    };
  });
  const ms = (group) => sum(p.runs.filter((r) => r.group === group).map((r) => r.wallMs));
  const firstRun = p.runs.find((r) => r.group === 'first_full');
  return {
    segments,
    totals: {
      finalMs: final?.durationMs ?? null,
      firstFullRecordingMs: firstRun?.wallMs ?? null,
      laterRecordingMs: firstRun === undefined ? null : ms('later'),
      recordingMs: firstRun === undefined ? null : ms('first_full') + ms('later'),
      failedTakesInFirstFullRecording: firstRun === undefined ? null
        : p.takes.filter((t) => t.run === firstRun.run && t.outcome !== 'completed').length,
      failedTakes: firstRun === undefined ? null : p.takes.filter((t) => t.outcome !== 'completed').length,
    },
  };
}

// What `comparison.complete` finds missing; [] when both approaches hold every segment and member of plan §10.3.
function comparisonProblems(comparison, facts) {
  const problems = [];
  const need = (ok, where) => { if (!ok) problems.push(where); };
  const walk = (v, where) => {
    if (typeof v === 'number') need(Number.isFinite(v), `${where}: ${v}`);
    else if (typeof v === 'object' && v !== null) for (const [k, x] of Object.entries(v)) walk(x, `${where}.${k}`);
  };
  walk(comparison, 'comparison');
  for (const key of Object.keys(PLANNED)) {
    const a = comparison[key];
    if (!isObject(a)) {
      problems.push(`${key} missing`);
      continue;
    }
    need(canonical(a.segments.map((s) => s.segmentId)) === canonical(facts.map((f) => f.segmentId)), `${key}: not every segment of the file`);
    for (const s of a.segments) {
      const at = `${key}.${s.segmentId}`;
      for (const k of ['narrationMs', 'roomMs', 'contentMs', 'missingMs', 'freezeMs']) need(isMs(s[k]), `${at}.${k}`);
      need(Array.isArray(s.holds) && s.holds.every((h) => ['live', 'freeze'].includes(h.kind) && isMs(h.holdMs)), `${at}.holds`);
      need(RESULTS.includes(s.result), `${at}.result: ${s.result}`);
      need(RESULTS.includes(s.afterFirstRecording.result) && isMs(s.afterFirstRecording.freezeMs), `${at}.afterFirstRecording`);
      need(Number.isInteger(s.takes) && s.takes > 0, `${at}.takes`);
      for (const t of [...s.retries, ...s.failedTakes]) {
        need(typeof t.category === 'string' && t.category !== '', `${at}: attempt ${t.attempt} of ${t.run} has no category`);
      }
    }
    for (const [k, v] of Object.entries(a.totals)) need(isMs(v), `${key}.totals.${k}`);
  }
  return problems;
}

// ---- main -------------------------------------------------------------------------------------------------------------

async function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`lane-c14: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  const m = {};
  let tools;
  let b14;
  let bundle;
  let hostExe;
  let demo;
  let facts;      // per segment of the file: { segmentId, narrationSegmentId, contentMs, roomMs }
  let u14;
  let folder;     // the user's voice folder; in no record and on no console line
  let head;
  let base;
  let notificationStateAtStart;
  try {
    if (process.platform !== 'win32') throw new Error('lane C14 runs on the Windows desktop only');
    if (!fs.existsSync(path.join(APP_DIR, 'node_modules', 'ajv', 'package.json'))) {
      throw new Error('apps/krate-demo/node_modules is not installed (run npm ci there first)');
    }
    const app = async (file, ...names) => {
      const module = await import(pathToFileURL(path.join(APP_DIR, file)).href);
      for (const name of names) {
        if (module[name] === undefined) throw new Error(`apps/krate-demo/${file} exports no ${name}`);
        m[name] = module[name];
      }
    };
    await app('src/capture/win32-query.ts', 'notificationState');
    await app('src/capture/seams.ts', 'productionSeams');
    await app('src/capture/ffmpeg-recorder.ts', 'locateTools');
    await app('src/engine/execution-log.ts', 'readExecutionLog');
    await app('src/engine/jobs.ts', 'readRunRecord');
    await app('src/engine/run-configuration.ts', 'readRunConfiguration');
    await app('src/metadata/sidecar.ts', 'readSidecar');
    await app('src/authoring/catalog-schema.ts', 'validateCatalogShape');
    await app('src/project/kinds.ts', 'expectedPath');
    await app('src/project/hash.ts', 'hashFile');
    await app('src/cli/narration-inputs.ts', 'loadNarrationProject');
    await app('src/narration/importer.ts', 'createNarrationImporter');
    await app('src/narration/voice-asset.ts', 'readVoiceAsset');
    await app('src/narration/constants.ts', 'NARRATION_GAP_MS', 'LIVE_HOLD_MAX_MS', 'FREEZE_HOLD_MAX_MS', 'VOICE_FIRST', 'INPUT_FORMATS');

    // 1. Those of lane C10.
    notificationStateAtStart = await m.notificationState(m.productionSeams.runTool, { ...process.env });
    if (notificationStateAtStart === 'QUNS_NOT_PRESENT') throw new Error('desktop locked or not present (notification state QUNS_NOT_PRESENT)');
    if (notificationStateAtStart === 'unknown') throw new Error('the notification state query failed (unknown): the desktop is not known to be unlocked');
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    tools = m.locateTools({ ...process.env }, fs.existsSync);
    if ('missing' in tools) throw new Error(`FFmpeg missing: ${tools.missing}`);
    b14 = requireLaneB14ForHead();
    hostExe = abs(b14.binaries.krateDemoHost.path);
    bundle = bundleOf(b14.binaries.profundum.path);
    for (const f of [`${REFERENCE}/demo.json`, `${REFERENCE}/run-configuration.json`, SIDECAR, C9_TAKES]) {
      if (!fs.existsSync(abs(f))) throw new Error(`${f} missing`);
    }
    const cfg = await m.readRunConfiguration(abs(REFERENCE));
    if (!cfg.ok) throw new Error(`${REFERENCE}/run-configuration.json: ${cfg.reason}: ${cfg.message}`);
    const c9Seeds = JSON.parse(fs.readFileSync(abs(C9_TAKES), 'utf8')).plugins?.find((p) => p?.key === 'profundum')?.seeds;
    if (!Array.isArray(c9Seeds) || c9Seeds.length === 0) throw new Error(`${C9_TAKES}: no Profundum seeds entry`);
    const held = (cfg.configuration.seeds ?? []).map(canonical);
    if (!c9Seeds.every((s) => held.includes(canonical(s)))) {
      throw new Error(`${REFERENCE}/run-configuration.json lacks the update-state seed of lane C9`);
    }

    demo = JSON.parse(fs.readFileSync(abs(`${REFERENCE}/demo.json`), 'utf8'));
    if (demo.schemaVersion !== 1) throw new Error(`${REFERENCE}/demo.json: schemaVersion ${demo.schemaVersion}, this lane reads 1`);
    if (demo.segments.length <= REPLACED_SEGMENT + 1) throw new Error(`${REFERENCE}/demo.json: fewer than three segments`);
    // Only a wait advances a segment's time, so its content is as long as its waits (FORMAT.md, the timeline rules).
    const contentOf = (s) => sum(s.actions.filter((a) => a.type === 'wait').map((a) => a.durationMs));
    facts = demo.segments.map((s, i) => {
      const next = demo.segments[i + 1];
      const contentMs = contentOf(s);
      return { segmentId: s.id, narrationSegmentId: s.narrationSegmentId, contentMs,
        roomMs: next === undefined ? contentMs : next.startTimeMs - s.startTimeMs };
    });

    // 2. The list and the voice files are those of lane U14's record.
    if (!fs.existsSync(abs(U14_RECORD))) throw new Error(`run lane U14 first (${U14_RECORD} missing)`);
    u14 = JSON.parse(fs.readFileSync(abs(U14_RECORD), 'utf8'));
    if (u14.schemaVersion !== 1) throw new Error(`${U14_RECORD}: schemaVersion ${u14.schemaVersion}, this lane reads 1`);
    if (u14.pass !== true) throw new Error(`lane U14 did not pass: ${u14.lastLine ?? 'no last line'}`);
    const diff = spawnSync('git', ['diff', '--quiet', 'HEAD', '--', SIDECAR], { cwd: REPO_ROOT, windowsHide: true });
    if (diff.status !== 0) throw new Error(`${SIDECAR} differs from its committed version (commit the corrected list, then run lane B14 again)`);
    const listHash = pronunciationHash(m.readSidecar(abs(SIDECAR)).sidecar.pronunciation);
    if (listHash !== u14.pronunciation.sha256) {
      throw new Error(`the committed pronunciation list has the hash ${listHash}, lane U14 recorded ${u14.pronunciation.sha256}`);
    }
    if (!fs.existsSync(U14_FOLDER_FILE)) throw new Error(`${U14_FOLDER_FILE} missing: run u14-record.mjs <folder> again`);
    const named = JSON.parse(fs.readFileSync(U14_FOLDER_FILE, 'utf8'));
    if (named.schemaVersion !== 1) throw new Error(`${U14_FOLDER_FILE}: schemaVersion ${named.schemaVersion}, this lane reads 1`);
    folder = path.resolve(named.folder);
    if (canonical(u14.files.map((f) => f.narrationSegmentId).sort()) !== canonical(facts.map((f) => f.narrationSegmentId).sort())) {
      throw new Error(`${U14_RECORD} does not hold one voice file per narration segment`);
    }
    for (const f of u14.files) {
      const file = path.join(folder, f.name);
      if (!fs.existsSync(file)) throw new Error(`voice file ${f.name} is not in the folder of lane U14`);
      if (sha256File(file) !== f.sha256) throw new Error(`voice file ${f.name} is not the one lane U14 recorded`);
    }
    // A file import-voice would match or refuse by its name, and that the record does not name (FR-008, FR-009).
    const extra = listDir(folder).filter((name) => {
      const { name: stem, ext } = path.parse(name);
      return (Object.hasOwn(m.INPUT_FORMATS, ext.toLowerCase()) || facts.some((f) => f.narrationSegmentId === stem))
        && !u14.files.some((f) => f.name === name);
    });
    if (extra.length > 0) throw new Error(`the folder of lane U14 holds voice files it did not record: ${extra.join(', ')}`);
    head = headCommit();
    base = phaseBase();
  } catch (err) {
    console.log(`lane-c14: refused: ${errText(err)}`);
    return 2;
  }

  // ---- the lane's own records and scratch (replaced) ----------------------------------------------------------------
  for (const d of [abs(OUT), WORK]) fs.rmSync(d, { recursive: true, force: true });
  for (const d of [abs(OUT), LOG_DIR, METADATA_TMP, REPLACEMENT_DIR]) fs.mkdirSync(d, { recursive: true });

  // The voice folder's path never enters a record or the console.
  const folderPattern = new RegExp([...new Set([folder, slash(folder)])].map((f) => RegExp.escape(f)).join('|'), 'gi');
  const clean = (v) => {
    if (typeof v === 'string') return v.replace(folderPattern, () => '<voice folder>');
    if (Array.isArray(v)) return v.map(clean);
    return isObject(v) ? Object.fromEntries(Object.entries(v).map(([k, x]) => [k, clean(x)])) : v;
  };
  const say = (line) => console.log(clean(line));
  const writeRecord = (file, value) => writeJson(`${OUT}/${file}`, clean(value));

  const record = {
    schemaVersion: 1, script: SCRIPT, command: `node ${SCRIPT}`, task: 'T044 (lane C14; plan §10.3)',
    startedAt: new Date().toISOString(), head, phaseBase: base,
    environment: { windows: `${os.type()} ${os.release()}`, node: process.version, work: WORK, notificationStateAtStart },
    binaries: Object.fromEntries(Object.entries(b14.binaries).map(([k, v]) => [k, { path: v.path, sha256: v.sha256 }])),
    laneU14: { pronunciation: u14.pronunciation, files: u14.files },
    sources: {}, replacement: null, commands: [], runs: [], takes: [], stopped: {}, listings: null, checks: [],
  };

  // Per project: the fits in order and the index of the one `comparison.json` uses, the runs, every take, every completed
  // recording ({ run, segmentId, log }), the stored voice lengths by narration ID, and why it stopped.
  const newProject = (key, name) => ({ key, dir: `${WORK}/${name}`, fits: [], finalFit: 0, marked: null, runs: [], takes: [],
    recordings: [], stored: new Map(), stopped: null });
  const A = newProject('estimates_first', 'project-a');
  const B = newProject('voice_first', 'project-b');

  // A failed step ends its own project; what was measured before it is kept.
  const step = async (p, title, body) => {
    if (p.stopped !== null) return;
    say(`-- ${p.key}: ${title}`);
    try {
      await body();
    } catch (err) {
      p.stopped = `${title}: ${errText(err)}`;
      record.stopped[p.key] = p.stopped;
      say(`   stopped: ${p.stopped}`);
    }
  };

  // One krate-demo command. `inspect` reads what it wrote, also after a failure.
  const command = async (p, name, args, { env = process.env, guardMs = COMMAND_GUARD_MS, inspect } = {}) => {
    const r = await runCommand(`${p.key}-${name}`, args, env, guardMs);
    record.commands.push({ project: p.key, name, command: `node ${MAIN_TS} ${args.join(' ')}`, ...r });
    say(`   ${name}: exit ${r.code}${r.timedOut ? ' (hang guard)' : ''}, ${r.wallMs} ms`);
    if (inspect !== undefined) inspect(r);
    if (r.code !== 0 || r.timedOut) throw new Error(`krate-demo ${name} ended with exit ${r.code}${r.error ? ` (${r.error})` : ''}, log ${r.log}`);
  };

  const readText = (file) => fs.readFileSync(file, 'utf8');

  // `krate-demo run`: its run record, its takes and the execution log of every completed one, version first.
  const recordDemo = async (p, name, group, extraArgs) => {
    const runsDir = path.join(p.dir, 'execution', 'runs');
    const before = new Set(listDir(runsDir));
    await command(p, name, ['run', p.dir, '--host', hostExe, ...extraArgs], { guardMs: RUN_GUARD_MS, inspect: (r) => {
      const fresh = listDir(runsDir).filter((n) => !before.has(n));
      if (fresh.length !== 1) throw new Error(`krate-demo ${name} ended with exit ${r.code} and made ${fresh.length} run directories`);
      const out = `${OUT}/runs/${p.key}-${name}`;
      const recordFile = path.join(runsDir, fresh[0], 'run-record.json');
      const runRecord = m.readRunRecord(readText(recordFile));
      fs.mkdirSync(abs(out), { recursive: true });
      fs.copyFileSync(recordFile, abs(`${out}/run-record.json`));
      p.runs.push({ project: p.key, run: name, group, runId: runRecord.runId, state: runRecord.state, wallMs: r.wallMs });
      for (const seg of runRecord.segments) {
        seg.attempts.forEach((a, i) => {
          const repeated = a.countsAsRetry ? seg.attempts[i - 1] : undefined;
          p.takes.push({ project: p.key, run: name, segmentId: seg.id, attempt: a.attempt, outcome: a.outcome, category: a.category,
            reason: a.reason, retry: a.countsAsRetry,
            repeats: repeated === undefined ? null : { category: repeated.category, reason: repeated.reason } });
          if (a.outcome !== 'completed') return;
          const logFile = path.resolve(p.dir, a.logPath ?? path.join(a.dir, 'execution-log.json'));
          const log = m.readExecutionLog(readText(logFile));
          fs.copyFileSync(logFile, abs(`${out}/${seg.id}.execution-log.json`));
          p.recordings.push({ run: name, segmentId: seg.id, log });
        });
      }
    } });
  };

  // `krate-demo import-voice`, then the voice records it left, version first.
  const importVoice = async (p, name, from) => {
    await command(p, name, ['import-voice', p.dir, '--from', from]);
    for (const { narrationSegmentId: id } of facts) {
      const file = path.join(p.dir, 'voice', `${id}.json`);
      const voice = m.readVoiceAsset(readText(file));
      const target = abs(`${OUT}/voices/${p.key}-${name}/${id}.json`);
      fs.mkdirSync(path.dirname(target), { recursive: true });
      fs.copyFileSync(file, target);
      p.stored.set(id, { durationMs: voice.wav.durationMs, sourceSha256: voice.source.sha256 });
    }
  };

  const fit = async (p) => {
    const project = await m.loadNarrationProject(p.dir, { ...process.env });
    const result = await m.createNarrationImporter().fit(project);
    p.fits.push(result);
    writeRecord(`fits/${p.key}-${p.fits.length}.json`, result);
    return result;
  };
  const segmentsOf = (result) => result.items.filter((x) => x.kind === 'segment');

  const replayHashes = async (p) => {
    const hashes = {};
    for (const { segmentId } of facts) {
      for (const kind of REPLAY_KINDS) {
        const relative = m.expectedPath(kind, segmentId);
        hashes[relative] = (await m.hashFile(path.join(p.dir, ...relative.split('/')))).sha256;
      }
    }
    return hashes;
  };

  // ---- step 1: the listing before, the sources' lengths, both projects ----------------------------------------------
  const listingBefore = `${OUT}/listing-before.json`;
  const listingAfter = `${OUT}/listing-after.json`;
  const lb = listing(listingBefore);
  for (const f of u14.files) {
    try {
      record.sources[f.narrationSegmentId] = { name: f.name, ...measureSource(tools, path.join(folder, f.name)) };
    } catch (err) {
      record.sources[f.narrationSegmentId] = { name: f.name, error: errText(err) };
    }
  }
  for (const p of [A, B]) {
    await step(p, 'step 1, the project and the pack', async () => {
      await command(p, 'init', ['init', p.dir, '--module', bundle]);
      for (const f of ['demo.json', 'run-configuration.json']) fs.copyFileSync(abs(`${REFERENCE}/${f}`), path.join(p.dir, f));
      const temp = path.resolve(METADATA_TMP);
      await command(p, 'metadata', ['metadata', p.dir, '--host', hostExe, '--sidecar', abs(SIDECAR)], { env: { ...process.env, TEMP: temp, TMP: temp } });
      await command(p, 'validate', ['validate', p.dir]);
      fs.mkdirSync(`${p.dir}-pack`, { recursive: true });
      await command(p, 'export-pack', ['export-pack', p.dir, '--out', `${p.dir}-pack`]);
    });
  }

  // ---- step 2: project A, estimates first ---------------------------------------------------------------------------
  await step(A, 'step 2, the recording with the file\'s timing, then the voice', async () => {
    await recordDemo(A, 'run', 'first_full', []);
    await importVoice(A, 'import-voice', folder);
    A.marked = segmentsOf(await fit(A)).filter((s) => s.result === 'needs_rerecording').map((s) => s.segmentId);
  });
  await step(A, 'step 2, the marked segments again', async () => {
    for (const id of A.marked) await recordDemo(A, `run-${id}`, 'later', ['--segment', id]);
    await fit(A);
    A.finalFit = 1;
  });

  // ---- step 3: project B, voice first -------------------------------------------------------------------------------
  await step(B, 'step 3, the voice, then the recording', async () => {
    await importVoice(B, 'import-voice-1', folder);
    await recordDemo(B, 'run', 'first_full', []);
    await importVoice(B, 'import-voice-2', folder);
    await fit(B);
  });
  // The comparison describes project B as step 3 left it: step 4 replaces a voice.
  const comparison = { schemaVersion: 1, head, reference: `${REFERENCE}/demo.json`,
    note: 'Lengths in ms. recordingMs, firstFullRecordingMs and laterRecordingMs are the wall clock of the `run` commands, host start '
      + 'included. A live hold is recorded time, a freeze hold is a frozen picture. afterFirstRecording is the fit before any segment '
      + 'was recorded again. The takes\' `run` is the command: `run` is the first full recording, `run-<segment id>` a later one.',
    shipped: { voiceFirst: m.VOICE_FIRST, narrationGapMs: m.NARRATION_GAP_MS, liveHoldMaxMs: m.LIVE_HOLD_MAX_MS, freezeHoldMaxMs: m.FREEZE_HOLD_MAX_MS },
    estimates_first: approachOf(A, facts), voice_first: approachOf(B, facts) };

  // ---- step 4: one voice file of project B replaced -----------------------------------------------------------------
  const replaced = facts[REPLACED_SEGMENT];
  let hashesBefore = null;
  let hashesAfter = null;
  const storedInStep3 = new Map(B.stored);
  await step(B, `step 4, the voice of ${replaced.segmentId} replaced`, async () => {
    hashesBefore = await replayHashes(B);
    const source = u14.files.find((f) => f.narrationSegmentId === replaced.narrationSegmentId);
    const copy = path.resolve(REPLACEMENT_DIR, `${replaced.narrationSegmentId}.wav`);
    runTool(tools.ffmpeg, ['-nostdin', '-v', 'error', '-protocol_whitelist', 'file,pipe', '-i', path.join(folder, source.name),
      '-map', '0:a:0', '-af', `apad=pad_dur=${ADDED_SILENCE_MS}ms`, '-c:a', 'pcm_f32le', copy]);
    record.replacement = { segmentId: replaced.segmentId, narrationSegmentId: replaced.narrationSegmentId, sha256: sha256File(copy),
      ...measureSource(tools, copy) };
    const added = record.replacement.durationMs - record.sources[replaced.narrationSegmentId].durationMs;
    if (!(Math.abs(added - ADDED_SILENCE_MS) <= CONTENT_BAR_MS)) throw new Error(`the copy is ${added} ms longer than its source, not ${ADDED_SILENCE_MS} ms`);
    await importVoice(B, 'import-voice-replacement', REPLACEMENT_DIR);
    await fit(B);
    hashesAfter = await replayHashes(B);
  });

  // ---- step 5: the comparison and the listing after -----------------------------------------------------------------
  writeRecord('comparison.json', comparison);
  const la = listing(listingAfter);
  const compared = lb.code === 0 && la.code === 0 ? compareListings(listingBefore, listingAfter) : { identical: false, lines: [] };
  record.listings = { before: { code: lb.code, error: lb.error }, after: { code: la.code, error: la.error }, ...compared };

  // ---- the checks of plan §10.3 -------------------------------------------------------------------------------------
  const check = (id, sc, title, pass, detail) => {
    record.checks.push({ id, sc, title, pass, detail });
    say(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}${pass ? '' : ` ${JSON.stringify(clean(detail))}`}`);
  };
  const notRun = (id, sc, title, why) => check(id, sc, title, false, { notRun: why ?? 'an earlier step failed' });

  const notZero = record.commands.filter((c) => c.code !== 0 || c.timedOut).map((c) => `${c.project} ${c.name}: exit ${c.code}`);
  const wanted = [...Object.entries(PLANNED).flatMap(([key, names]) => names.map((name) => [key, name])),
    ...(A.marked ?? []).map((id) => [A.key, `run-${id}`])];
  const missing = wanted.filter(([key, name]) => !record.commands.some((c) => c.project === key && c.name === name))
    .map(([key, name]) => `${key} ${name}`);
  if (A.marked === null) missing.push(`${A.key}: the segments to record again are not known`);
  check('commands', 'SC-017', `every krate-demo command exits 0 (${record.commands.length} run)`, notZero.length === 0 && missing.length === 0,
    { notZero, notRun: missing });

  const [b1, b2] = B.fits;
  const resultTitle = 'project B after step 3: every segment fits';
  if (b1 === undefined) notRun('fits.result', 'SC-017', resultTitle, B.stopped);
  else {
    const results = segmentsOf(b1).map((s) => ({ segmentId: s.segmentId, result: s.result, missingMs: s.missingMs }));
    check('fits.result', 'SC-017', resultTitle, results.length === facts.length && results.every((r) => r.result === 'fits'), { results });
  }

  const overlapTitle = 'project B after steps 3 and 4: no narration ends later than the next one starts';
  if (b1 === undefined || b2 === undefined) notRun('fits.overlap', 'SC-017', overlapTitle, B.stopped);
  else {
    const overlaps = [b1, b2].flatMap((f, n) => segmentsOf(f).flatMap((s, i, all) => {
      const next = all[i + 1];
      return next !== undefined && !(s.narration.endMs <= next.narration.startMs)
        ? [{ afterStep: n + 3, segmentId: s.segmentId, endMs: s.narration.endMs, nextStartMs: next.narration.startMs }] : [];
    }));
    const complete = [b1, b2].every((f) => segmentsOf(f).length === facts.length);
    check('fits.overlap', 'SC-017', overlapTitle, complete && overlaps.length === 0, { overlaps, complete });
  }

  const duration = (id, measured, stored, why) => {
    const title = `the stored duration is within ${DURATION_BAR_MS} ms of the measured one`;
    if (measured?.durationMs === undefined || stored.some((s) => s.durationMs === undefined)) {
      notRun(`duration.${id}`, 'SC-017', title, measured?.error ?? why);
      return;
    }
    const rows = stored.map((s) => ({ ...s, differenceMs: s.durationMs - measured.durationMs }));
    check(`duration.${id}`, 'SC-017', `${title} (${rows.map((r) => `${r.differenceMs.toFixed(3)} ms`).join(', ')})`,
      rows.every((r) => Math.abs(r.differenceMs) <= DURATION_BAR_MS), { measuredMs: measured.durationMs, stored: rows });
  };
  for (const { narrationSegmentId: id } of facts) {
    duration(id, record.sources[id], [
      { project: A.key, durationMs: A.stored.get(id)?.durationMs },
      { project: B.key, durationMs: storedInStep3.get(id)?.durationMs },
    ], A.stopped ?? B.stopped);
  }
  // The stored voice counts only when it was made from the copy.
  const storedCopy = B.stored.get(replaced.narrationSegmentId);
  duration(`${replaced.narrationSegmentId}.replacement`, record.replacement,
    [{ project: B.key, durationMs: storedCopy?.sourceSha256 === record.replacement?.sha256 ? storedCopy?.durationMs : undefined }],
    B.stopped ?? 'the stored voice was not made from the copy');

  const replaceTitle = `replacing the voice of ${replaced.segmentId} leaves the fit of every other segment`;
  if (b1 === undefined || b2 === undefined) notRun('replace.fit', 'SC-017', replaceTitle, B.stopped);
  else {
    const after = new Map(segmentsOf(b2).map((s) => [s.segmentId, s]));
    const lengthOf = (s) => s.narration.endMs - s.narration.startMs;
    const others = segmentsOf(b1).filter((s) => s.segmentId !== replaced.segmentId);
    const changed = others.flatMap((s) => {
      const t = after.get(s.segmentId);
      if (t === undefined) return [`${s.segmentId}: missing`];
      return [
        ...(s.contentMs === t.contentMs ? [] : [`${s.segmentId}: content ${s.contentMs}, then ${t.contentMs}`]),
        ...(canonical(s.holds) === canonical(t.holds) ? [] : [`${s.segmentId}: holds`]),
        ...(Math.abs(lengthOf(s) - lengthOf(t)) <= FLOAT_SLACK_MS ? [] : [`${s.segmentId}: narration ${lengthOf(s)}, then ${lengthOf(t)}`]),
        ...(s.result === t.result ? [] : [`${s.segmentId}: ${s.result}, then ${t.result}`]),
      ];
    });
    check('replace.fit', 'SC-017', replaceTitle, others.length === facts.length - 1 && changed.length === 0, { changed, compared: others.length });
  }

  const hashesTitle = 'replacing one voice file changes no execution log and no recording';
  if (hashesBefore === null || hashesAfter === null) notRun('replace.hashes', 'SC-017', hashesTitle, B.stopped);
  else {
    const files = Object.keys(hashesBefore);
    const changed = files.filter((f) => hashesBefore[f] !== hashesAfter[f]);
    check('replace.hashes', 'SC-017', `${hashesTitle} (${changed.length} of ${files.length} changed)`, changed.length === 0, { changed, hashes: hashesBefore });
  }

  // Every recording with live holds, of both projects: the content against the file's length plus the log's holds.
  let liveHeld = 0;
  for (const { segmentId, contentMs } of facts) {
    const absent = [[B, true], [A, A.marked?.includes(segmentId) ?? false]].flatMap(([p, needed]) => {
      const group = p === B ? 'run' : `run-${segmentId}`;
      return needed && !p.recordings.some((r) => r.segmentId === segmentId && r.run === group) ? [`${p.key} ${group}`] : [];
    });
    const rows = [A, B].flatMap((p) => p.recordings.filter((r) => r.segmentId === segmentId && (r.log.narrationTiming?.holds.length ?? 0) > 0)
      .map(({ run, log }) => {
        const holdsMs = sum(log.narrationTiming.holds.map((h) => h.holdMs));
        const content = log.capture?.content ?? null;
        const recordedMs = content === null ? null : ((content.endSample - content.startSample) * 1000) / log.capture.host.sampleRate;
        return { project: p.key, run, holds: log.narrationTiming.holds, plannedMs: contentMs + holdsMs, recordedMs };
      }));
    liveHeld += rows.length;
    const title = `each recording with live holds is within ${CONTENT_BAR_MS} ms of the planned length`;
    if (absent.length > 0) check(`content.${segmentId}`, 'SC-017', title, false, { notRun: `no completed recording: ${absent.join(', ')}`, rows });
    else if (rows.length > 0) {
      check(`content.${segmentId}`, 'SC-017', `${title} (${rows.length})`,
        rows.every((r) => r.recordedMs !== null && Math.abs(r.recordedMs - r.plannedMs) <= CONTENT_BAR_MS), { rows });
    }
  }
  record.recordingsWithLiveHolds = liveHeld;
  say(`recordings with live holds: ${liveHeld}`);

  const packs = [A, B].map((p) => {
    try {
      const catalog = JSON.parse(readText(`${p.dir}-pack/${demo.pluginId}-authoring-pack/catalog.json`));
      if (catalog.schemaVersion !== 1) throw new Error(`catalog.json: schemaVersion ${catalog.schemaVersion}, this lane reads 1`);
      const issue = m.validateCatalogShape(catalog)[0];
      if (issue !== undefined) throw new Error(`catalog.json fails its schema at ${issue.instancePath || '/'}: ${issue.message}`);
      return { project: p.key, sha256: pronunciationHash(catalog.pronunciation) };
    } catch (err) {
      return { project: p.key, sha256: null, error: errText(err) };
    }
  });
  check('pack.list', 'SC-017', 'the list in both exported packs has the hash of lane U14\'s record',
    packs.every((p) => p.sha256 === u14.pronunciation.sha256), { expected: u14.pronunciation.sha256, packs });

  check('listings', 'SC-017', 'system-listing.mjs --compare finds the listings before and after identical', compared.identical, record.listings);

  const problems = comparisonProblems(comparison, facts);
  check('comparison.complete', 'SC-018', 'comparison.json holds both approaches with every segment and every member', problems.length === 0, { problems });

  // ---- record -------------------------------------------------------------------------------------------------------
  record.runs = [...A.runs, ...B.runs];
  record.takes = [...A.takes, ...B.takes];
  record.finishedAt = new Date().toISOString();
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.id);
  record.pass = failed.length === 0;
  record.lastLine = record.pass
    ? `lane-c14: PASS ${record.checks.length}/${record.checks.length} checks`
    : `lane-c14: FAIL ${failed.join(', ')} (${record.checks.length - failed.length}/${record.checks.length} checks passed)`;
  writeRecord('result.json', record);
  console.log(`record ${OUT}/result.json, ${OUT}/comparison.json`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
