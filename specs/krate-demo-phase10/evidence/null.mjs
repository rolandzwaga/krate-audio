// null.mjs -- the null of lane C10 (specs/krate-demo-phase10 tasks.md T042; plan §10.2 "`null.mjs`", binding; spec
// SC-001, SC-003, SC-019). Lane code: never a gate, never shipped. Run by lane-c10.mjs as its step (8), or by the main
// loop on the records lane C10 left; never by an agent. Reads no stdin, asks nothing, opens no socket, launches nothing.
//
// CLI: node specs/krate-demo-phase10/evidence/null.mjs        (no arguments)
//
// Input: records/lane-c10/takes.json, written by lane-c10.mjs after its runs:
//   { "format": "krate-demo-phase10-lane-c10-takes", "version": 1,
//     "runs": [ { "label", "project": "profundum" | "fixture", "group": "full" | "segment", "ordinal",
//                 "segments": [ { "segmentId", "segmentIndex", "log": "<repo-relative copy of the attempt's
//                                 execution-log.json>", "wav": "<absolute path of the copied plugin-audio.wav>",
//                                 "wavSha256" } ] } ] }
//   The WAV copies stay under F:/tmp/krate-demo-phase10/ (no media file enters the repo).
//
// Version first (FR-069): every execution log is loaded with readExecutionLog (apps/krate-demo/src/engine/
// execution-log.ts:144, `schemaVersion` before any other member, then the schema), through Node 24 type stripping. A
// refusal is a lane precondition failure: exit 2, the file and the reason named, before any comparison. takes.json is
// checked by its own format and version the same way.
//
// The null (plan §10.2; spec SC-001 "Bars"): each WAV is read with readWav (apps/krate-demo/src/capture/wav.ts:67) and
// aligned at frame index `contentStartSample - wavStartSample` from the execution log's `take` (plan §3.10 PD15); the
// content interval is the capture record's `content` [startSample, endSample) (absolute host samples,
// src/capture/controller.ts:775), whose start must equal `take.contentStartSample`. Per channel,
// 20·log10(rms(a - b) / rms(a)) over the whole interval (no window excluded, DS14), the form of
// apps/krate-demo/tests/host-real/host-profundum.adapter.test.ts:24-25; the worst channel is reported. A channel whose
// rms(a) is below -60 dBFS (SC-001's reference floor, the capture default audioFloorDbfs,
// apps/krate-demo/src/capture/configuration.ts:39) is refused and fails, rather than divided by. Never a digest of float
// samples: the only hashes are of the files, to tie each WAV copy to the log that names it.
//
// The comparisons:
//   SC-001: the 5 complete Profundum runs, per segment, the 10 pairs (a, b) with a the lower-numbered run;
//   SC-019: the 3 complete fixture runs, per segment, the 3 pairs;
//   SC-003: each `--segment` re-run's segment against the same segment of every complete run of its project (a = the
//           complete run, b = the re-run), for the fixture and for Profundum.
// The live actions' silent windows (DS14) are printed per run with the measured issue and completion samples: plan
// §3.14 "The silent window of j3" and the Profundum reference README's table.
//
// Record: records/lane-c10/null.json. Last line: `null: PASS <n>/<n> comparisons` or `null: FAIL ...`.
// Exit codes: 0 every comparison passed; 1 a bar failed; 2 usage or a refused input (takes.json, a log).

import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

import { RECORDS_DIR, REPO_ROOT, sha256File, writeJson } from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase10/evidence/null.mjs';
const USAGE = `usage: node ${SCRIPT} (no arguments)`;
const OUT = `${RECORDS_DIR}/lane-c10`;
const TAKES = `${OUT}/takes.json`;
const TAKES_FORMAT = 'krate-demo-phase10-lane-c10-takes';
const TAKES_VERSION = 1;
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');

const NULL_BAR_DB = -80;    // SC-001, SC-003, SC-019: worst channel at most -80 dB
const FLOOR_DBFS = -60;     // SC-001's reference floor (capture default audioFloorDbfs, src/capture/configuration.ts:39)

// Complete runs per project (SC-001: 5 Profundum runs; SC-019: 3 fixture runs).
const FULL_RUNS = Object.freeze({ profundum: 5, fixture: 3 });
const PLAN = Object.freeze([
  { sc: 'SC-001', project: 'profundum', kind: 'pairs' },
  { sc: 'SC-019', project: 'fixture', kind: 'pairs' },
  { sc: 'SC-003', project: 'fixture', kind: 'rerun' },
  { sc: 'SC-003', project: 'profundum', kind: 'rerun' },
]);

// The live actions' silent windows, content ms within the segment: plan §3.14 "The silent window of j3 (DS14)" (the
// plugin is silent over [2600, 3900): j0's note-off 600 + the 2000 ms release allowance, to j11's note-on 3900; the load
// at 3000 settles by 3300). The Profundum reference README holds the same table (tasks.md T043); a README that no longer
// names both numbers is reported, so a lengthened wait (plan §3.14 release paragraph) cannot go unnoticed here.
const SILENT_WINDOWS = Object.freeze([
  { project: 'profundum', segmentId: 'preset_change', fromMs: 2600, toMs: 3900,
    source: 'plan §3.14 "The silent window of j3"; apps/krate-demo/tests/fixtures/demo-files/profundum-reference/README.md' },
]);
const PROFUNDUM_README = 'apps/krate-demo/tests/fixtures/demo-files/profundum-reference/README.md';

const abs = (p) => path.resolve(REPO_ROOT, p);
const errText = (err) => (err instanceof Error ? err.message : String(err));
const isObject = (v) => typeof v === 'object' && v !== null && !Array.isArray(v);
const dbText = (db) => (db === null ? 'exact' : `${db.toFixed(2)} dB`);

class Refusal extends Error {}

// takes.json, its format and version first.
function readTakes() {
  const file = abs(TAKES);
  if (!fs.existsSync(file)) throw new Refusal(`${TAKES}: missing (lane-c10.mjs writes it after its runs)`);
  let value;
  try {
    value = JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch (err) {
    throw new Refusal(`${TAKES}: not JSON (${errText(err)})`);
  }
  if (!isObject(value)) throw new Refusal(`${TAKES}: not a JSON object`);
  if (value.format !== TAKES_FORMAT || value.version !== TAKES_VERSION) {
    throw new Refusal(`${TAKES}: format ${JSON.stringify(value.format)} version ${JSON.stringify(value.version)}, `
      + `this script reads ${TAKES_FORMAT} version ${TAKES_VERSION}`);
  }
  if (!Array.isArray(value.runs)) throw new Refusal(`${TAKES}: no runs array`);
  for (const r of value.runs) {
    if (!isObject(r) || typeof r.label !== 'string' || !(r.project in FULL_RUNS) || !['full', 'segment'].includes(r.group)
      || !Array.isArray(r.segments)) {
      throw new Refusal(`${TAKES}: a run entry lacks label, project, group or segments (${JSON.stringify(r).slice(0, 200)})`);
    }
  }
  return value.runs;
}

// Every log through readExecutionLog (version first); a refusal names the file. Returns Map<logPath, ExecutionLog>.
function loadLogs(runs, readExecutionLog) {
  const logs = new Map();
  for (const r of runs) {
    for (const s of r.segments) {
      if (typeof s.log !== 'string') throw new Refusal(`${TAKES}: run ${r.label} segment ${s.segmentId}: no log path`);
      if (logs.has(s.log)) continue;
      let text;
      try {
        text = fs.readFileSync(abs(s.log), 'utf8');
      } catch (err) {
        throw new Refusal(`${s.log}: unreadable (${errText(err)})`);
      }
      try {
        logs.set(s.log, readExecutionLog(text));
      } catch (err) {
        throw new Refusal(`${s.log}: ${errText(err)}`);
      }
    }
  }
  return logs;
}

// One take's WAV, read once: { wav } or { error }. The copy's SHA-256 must equal the one lane-c10 recorded.
async function loadWav(cache, seg, readWav) {
  if (cache.has(seg.wav)) return cache.get(seg.wav);
  let entry;
  if (typeof seg.wav !== 'string' || !fs.existsSync(seg.wav)) {
    entry = { error: `WAV copy missing: ${seg.wav}` };
  } else if (typeof seg.wavSha256 === 'string' && sha256File(seg.wav) !== seg.wavSha256) {
    entry = { error: `WAV copy ${seg.wav} differs from the SHA-256 lane-c10 recorded` };
  } else {
    const r = await readWav(seg.wav);
    entry = r.ok ? { wav: r.wav } : { error: `WAV refused: ${r.reason}` };
  }
  cache.set(seg.wav, entry);
  return entry;
}

// The take's alignment: { start (WAV frame of the content start), frames (content length), sampleRate } or { error }.
function alignmentOf(log) {
  const take = log.take;
  const content = log.capture?.content ?? null;
  if (take === null) return { error: 'the log has no take' };
  if (take.wavStartSample === null) return { error: 'take.wavStartSample is null (no host.log start event)' };
  if (content === null) return { error: 'the capture record has no content range' };
  if (content.startSample !== take.contentStartSample) {
    return { error: `capture content start ${content.startSample} differs from take.contentStartSample ${take.contentStartSample}` };
  }
  return { start: take.contentStartSample - take.wavStartSample, frames: content.endSample - content.startSample,
    sampleRate: take.sampleRate };
}

// The null of b against a over a's content interval (plan §10.2), per channel and worst channel.
function nullOf(a, b) {
  const fail = (reason) => ({ pass: false, reason, channels: [], worstNullDb: null });
  if (a.error) return fail(`a: ${a.error}`);
  if (b.error) return fail(`b: ${b.error}`);
  const al = alignmentOf(a.log);
  const bl = alignmentOf(b.log);
  if (al.error) return fail(`a: ${al.error}`);
  if (bl.error) return fail(`b: ${bl.error}`);
  if (al.frames !== bl.frames) return fail(`content lengths differ: a ${al.frames} frames, b ${bl.frames}`);
  if (al.frames <= 0) return fail(`empty content interval (${al.frames} frames)`);
  if (a.wav.channels !== b.wav.channels) return fail(`channel counts differ: a ${a.wav.channels}, b ${b.wav.channels}`);
  if (a.wav.sampleRate !== b.wav.sampleRate) return fail(`sample rates differ: a ${a.wav.sampleRate}, b ${b.wav.sampleRate}`);
  for (const [name, w, l] of [['a', a.wav, al], ['b', b.wav, bl]]) {
    if (l.start < 0 || l.start + l.frames > w.frames) {
      return fail(`${name}: content [${l.start}, ${l.start + l.frames}) lies outside the WAV's ${w.frames} frames`);
    }
  }
  const ch = a.wav.channels;
  const channels = [];
  for (let c = 0; c < ch; ++c) {
    let sumA = 0;
    let sumD = 0;
    for (let i = 0; i < al.frames; ++i) {
      const x = a.wav.samples[(al.start + i) * ch + c];
      const y = b.wav.samples[(bl.start + i) * ch + c];
      sumA += x * x;
      sumD += (x - y) * (x - y);
    }
    const rmsA = Math.sqrt(sumA / al.frames);
    const rmsD = Math.sqrt(sumD / al.frames);
    const rmsADbfs = rmsA > 0 && Number.isFinite(rmsA) ? 20 * Math.log10(rmsA) : null;
    const floorOk = rmsADbfs !== null && rmsADbfs >= FLOOR_DBFS;
    let nullDb = null;
    let exactNull = false;
    if (floorOk) {
      if (rmsD === 0) exactNull = true;
      else nullDb = 20 * Math.log10(rmsD / rmsA);
    }
    const pass = floorOk && Number.isFinite(rmsD) && (exactNull || nullDb <= NULL_BAR_DB);
    channels.push({ channel: c, rmsADbfs, floorOk, nullDb, exactNull, pass,
      refused: floorOk ? null : `rms(a) ${rmsADbfs === null ? 'is 0' : `${rmsADbfs.toFixed(2)} dBFS`} is below the ${FLOOR_DBFS} dBFS floor` });
  }
  const measured = channels.filter((c) => c.floorOk && !c.exactNull).map((c) => c.nullDb);
  const worstNullDb = measured.length > 0 ? Math.max(...measured) : null;
  const pass = channels.length > 0 && channels.every((c) => c.pass);
  return { pass, reason: pass ? null : channels.find((c) => !c.pass)?.refused ?? `a channel nulls above ${NULL_BAR_DB} dB`,
    frames: al.frames, sampleRate: al.sampleRate, alignment: { a: al.start, b: bl.start }, channels, worstNullDb };
}

// The live actions of one log with their measured issue and completion, in content ms. `live.issueSample` and
// `live.completionSample` are the loop's sample count (`stats.samples`, plan §3.5 step 10: issued when the loop reaches
// `contentStartSample + L.sample`), so the content position is the difference from `take.contentStartSample`.
function liveActionsOf(run, seg, log) {
  if (log.take === null) return [];
  const toMs = (s) => (typeof s === 'number' ? ((s - log.take.contentStartSample) * 1000) / log.take.sampleRate : null);
  const window = SILENT_WINDOWS.find((w) => w.project === run.project && w.segmentId === seg.segmentId) ?? null;
  return log.actions.filter((a) => isObject(a.live) && ('issueSample' in a.live || 'latenessMs' in a.live)).map((a) => {
    const issueMs = toMs(a.live.issueSample);
    const completionMs = toMs(a.live.completionSample);
    return { run: run.label, segmentId: seg.segmentId, path: a.path, type: a.type, cursorMs: a.cursorMs,
      issueSample: a.live.issueSample ?? null, completionSample: a.live.completionSample ?? null,
      issueMs, completionMs, latenessMs: a.live.latenessMs ?? null,
      window: window === null ? null : { fromMs: window.fromMs, toMs: window.toMs, source: window.source },
      insideWindow: window === null || issueMs === null || completionMs === null ? null
        : issueMs >= window.fromMs && completionMs < window.toMs };
  });
}

async function main(argv) {
  if (argv.length !== 0) {
    console.log(`null: refused: unexpected argument "${argv[0]}" (${USAGE})`);
    return 2;
  }
  const record = { script: SCRIPT, command: `node ${SCRIPT}`, task: 'T042 (lane C10 step 8; plan §10.2 "null.mjs")',
    startedAt: new Date().toISOString(), barDb: NULL_BAR_DB, floorDbfs: FLOOR_DBFS,
    form: '20·log10(rms(a - b) / rms(a)) per channel over [contentStart, contentEnd), aligned at contentStartSample - wavStartSample; worst channel',
    comparisons: [], silentWindows: [], summary: {} };

  let runs;
  let logs;
  let readWav;
  try {
    runs = readTakes();
    const { readExecutionLog } = await import(pathToFileURL(path.join(APP_DIR, 'src/engine/execution-log.ts')).href);
    ({ readWav } = await import(pathToFileURL(path.join(APP_DIR, 'src/capture/wav.ts')).href));
    logs = loadLogs(runs, readExecutionLog);   // every log before any comparison (FR-069)
  } catch (err) {
    const reason = err instanceof Refusal ? err.message : `cannot load the inputs: ${errText(err)}`;
    record.refused = reason;
    record.lastLine = `null: refused: ${reason}`;
    writeJson(`${OUT}/null.json`, record);
    console.log(record.lastLine);
    return 2;
  }

  const cache = new Map();
  const takeOf = async (run, seg) => {
    const w = await loadWav(cache, seg, readWav);
    return { label: run.label, log: logs.get(seg.log), wav: w.wav ?? null, error: w.error ?? null };
  };
  const compare = async (sc, project, segmentId, ra, sa, rb, sb) => {
    const a = await takeOf(ra, sa);
    const b = await takeOf(rb, sb);
    const r = nullOf(a, b);
    const row = { sc, project, segmentId, a: ra.label, b: rb.label, ...r };
    record.comparisons.push(row);
    console.log(`${r.pass ? 'PASS' : 'FAIL'} ${sc} ${project} ${segmentId} ${ra.label} vs ${rb.label}: worst `
      + `${r.channels.length === 0 ? 'n/a' : dbText(r.worstNullDb)}${r.pass ? '' : ` (${r.reason})`}`);
    return r.pass;
  };

  for (const p of PLAN) {
    const key = `${p.sc} ${p.project}`;
    const full = runs.filter((r) => r.project === p.project && r.group === 'full').sort((x, y) => x.ordinal - y.ordinal);
    const problems = [];
    if (full.length !== FULL_RUNS[p.project]) problems.push(`expected ${FULL_RUNS[p.project]} complete runs, found ${full.length}`);
    const ids = full.length > 0 ? full[0].segments.map((s) => s.segmentId) : [];
    for (const r of full) {
      const mine = r.segments.map((s) => s.segmentId);
      if (mine.join('\n') !== ids.join('\n')) problems.push(`${r.label} holds segments [${mine}], ${full[0].label} [${ids}]`);
    }
    let passed = 0;
    let count = 0;
    if (p.kind === 'pairs') {
      for (const id of ids) {
        for (let i = 0; i < full.length; ++i) {
          for (let j = i + 1; j < full.length; ++j) {
            const sa = full[i].segments.find((s) => s.segmentId === id);
            const sb = full[j].segments.find((s) => s.segmentId === id);
            if (!sa || !sb) continue;
            count += 1;
            if (await compare(p.sc, p.project, id, full[i], sa, full[j], sb)) passed += 1;
          }
        }
      }
    } else {
      const reruns = runs.filter((r) => r.project === p.project && r.group === 'segment');
      if (reruns.length === 0) problems.push('no --segment re-run');
      for (const rr of reruns) {
        if (rr.segments.length === 0) problems.push(`${rr.label} holds no completed segment`);
        for (const sb of rr.segments) {
          for (const rf of full) {
            const sa = rf.segments.find((s) => s.segmentId === sb.segmentId);
            if (!sa) {
              problems.push(`${rf.label} holds no segment ${sb.segmentId}`);
              continue;
            }
            count += 1;
            if (await compare(p.sc, p.project, sb.segmentId, rf, sa, rr, sb)) passed += 1;
          }
        }
      }
    }
    record.summary[key] = { pass: problems.length === 0 && count > 0 && passed === count, comparisons: count, passed, problems };
    for (const q of problems) console.log(`FAIL ${key}: ${q}`);
  }

  // The live actions' silent windows, per run (printed; the null above covers the whole content interval).
  for (const run of runs) {
    for (const seg of run.segments) {
      for (const row of liveActionsOf(run, seg, logs.get(seg.log))) {
        record.silentWindows.push(row);
        const w = row.window === null ? 'no window listed' : `window [${row.window.fromMs}, ${row.window.toMs}) ms`;
        const fmt = (ms) => (ms === null ? 'n/a' : `${ms.toFixed(1)} ms`);
        console.log(`window ${row.run} ${row.segmentId} ${row.path} (${row.type}): issued ${fmt(row.issueMs)}, completed `
          + `${fmt(row.completionMs)}, ${w}${row.insideWindow === null ? '' : row.insideWindow ? ', inside' : ', OUTSIDE'}`);
      }
    }
  }
  let readmeText = null;
  try {
    readmeText = fs.readFileSync(abs(PROFUNDUM_README), 'utf8');
  } catch {
    readmeText = null;
  }
  record.readme = SILENT_WINDOWS.map((w) => ({ segmentId: w.segmentId, fromMs: w.fromMs, toMs: w.toMs, file: PROFUNDUM_README,
    namesBoth: readmeText !== null && readmeText.includes(String(w.fromMs)) && readmeText.includes(String(w.toMs)) }));
  for (const r of record.readme) {
    if (!r.namesBoth) console.log(`note: ${PROFUNDUM_README} does not name both ${r.fromMs} and ${r.toMs}: update SILENT_WINDOWS`);
  }

  const rows = record.comparisons;
  const failedKeys = Object.entries(record.summary).filter(([, s]) => !s.pass).map(([k]) => k);
  record.pass = failedKeys.length === 0;
  record.finishedAt = new Date().toISOString();
  record.lastLine = record.pass
    ? `null: PASS ${rows.length}/${rows.length} comparisons`
    : `null: FAIL ${failedKeys.join(', ')} (${rows.filter((r) => r.pass).length}/${rows.length} comparisons passed)`;
  writeJson(`${OUT}/null.json`, record);
  console.log(`record ${OUT}/null.json`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
