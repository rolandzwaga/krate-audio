// null.mjs -- the null of lane C12 (specs/krate-demo-phase12 tasks.md T025; plan §10 "C12, in order" step 5; spec SC-025
// "The null form", SC-026). Phase 10's null (specs/krate-demo-phase10/evidence/null.mjs) for this phase's pairs of runs.
// Lane code: never a gate, never shipped. Run by lane-c12.mjs, or by the main loop on the records that lane left. Reads no
// stdin, asks nothing, opens no socket, launches nothing, so it has no busy-machine check.
//
// CLI: node specs/krate-demo-phase12/evidence/null.mjs        (no arguments)
//
// Input: records/lane-c12/takes.json, written by lane-c12.mjs after its recorded runs:
//   { "format": "krate-demo-phase12-lane-c12-takes", "version": 1,
//     "runs": [ { "label", "project": "profundum" | "fixture", "group": "presentation" | "plain",
//                 "segments": [ { "segmentId", "log": "<repo-relative copy of the kept attempt's execution-log.json>",
//                                 "wav": "<absolute path of the copied plugin-audio.wav>", "wavSha256" } ] } ] }
//   `plain` is the copy of the demo file without presentation actions. One run of each group per project. The WAV copies
//   stay under F:/tmp/krate-demo-phase12/ (no media file enters the repo).
//
// Version first: every execution log is loaded with readExecutionLog (apps/krate-demo/src/engine/execution-log.ts), which
// checks `schemaVersion` before any other member, through Node 24 type stripping. A refusal ends the script with exit 2
// before any comparison. takes.json is checked by its own format and version the same way.
//
// The null: per segment and channel, 20*log10(rms(a - b) / rms(a)), with a the plain run and b the run with presentation
// actions. Each WAV (readWav, apps/krate-demo/src/capture/wav.ts) is aligned at frame `contentStartSample -
// wavStartSample` of its log's `take`. The interval is a's whole content. b's content may end later, because a marker
// that waits for a must-complete action extends it (FR-045); a shorter one is refused. The worst channel counts. A
// channel whose rms(a) is below -60 dBFS fails rather than being divided by, so silence cannot pass. Never a digest of
// float samples: the only hashes tie each WAV copy to the take that names it.
//
// Record: records/lane-c12/null.json, with `summary` keyed "SC-025 profundum" and "SC-026 fixture". Last line:
// `null: PASS <n>/<n> comparisons`, `null: FAIL ...` or `null: refused: ...`.
// Exit codes: 0 every comparison passed; 1 a bar failed; 2 usage or a refused input (takes.json, a log).

import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

import { RECORDS_DIR, REPO_ROOT, sha256File, writeJson } from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase12/evidence/null.mjs';
const OUT = `${RECORDS_DIR}/lane-c12`;
const TAKES = `${OUT}/takes.json`;
const TAKES_FORMAT = 'krate-demo-phase12-lane-c12-takes';
const TAKES_VERSION = 1;
const APP_DIR = path.join(REPO_ROOT, 'apps', 'krate-demo');

const NULL_BAR_DB = -80; // the worst channel at most this
const FLOOR_DBFS = -60;  // every channel of the reference at least this

const PLAN = Object.freeze([{ sc: 'SC-025', project: 'profundum' }, { sc: 'SC-026', project: 'fixture' }]);
const GROUPS = Object.freeze(['plain', 'presentation']);

const abs = (p) => path.resolve(REPO_ROOT, p);
const errText = (err) => (err instanceof Error ? err.message : String(err));

// ---- pure parts (null.test.mjs) ---------------------------------------------------------------------------------------

/**
 * The comparisons of the lane, the plain run of each project as the reference `a`.
 * -> { pairs: [{ sc, project, segmentId, a: { run, segment }, b: { run, segment } }], problems: [{ sc, project, text }] }
 */
export function planComparisons(runs) {
  const pairs = [];
  const problems = [];
  for (const { sc, project } of PLAN) {
    const of = Object.fromEntries(GROUPS.map((g) => [g, runs.filter((r) => r.project === project && r.group === g)]));
    const miscounted = GROUPS.filter((g) => of[g].length !== 1);
    if (miscounted.length > 0) {
      problems.push({ sc, project, text: miscounted.map((g) => `expected 1 ${g} run, found ${of[g].length}`).join('; ') });
      continue;
    }
    const [[a], [b]] = GROUPS.map((g) => of[g]);
    const [idsA, idsB] = [a, b].map((r) => r.segments.map((s) => s.segmentId));
    if (idsA.join('\n') !== idsB.join('\n')) {
      problems.push({ sc, project, text: `${a.label} holds segments [${idsA}], ${b.label} [${idsB}]` });
    } else if (idsA.length === 0) {
      problems.push({ sc, project, text: 'the runs hold no segment' });
    } else {
      idsA.forEach((segmentId, i) => pairs.push({
        sc, project, segmentId, a: { run: a, segment: a.segments[i] }, b: { run: b, segment: b.segments[i] },
      }));
    }
  }
  return { pairs, problems };
}

// The take's alignment: { start (WAV frame of the content start), frames (content length) } or { error }.
function alignmentOf(log) {
  const take = log.take;
  const content = log.capture?.content ?? null;
  if (take === null) return { error: 'the log has no take' };
  if (take.wavStartSample === null) return { error: 'take.wavStartSample is null (no host.log start event)' };
  if (content === null) return { error: 'the capture record has no content range' };
  if (content.startSample !== take.contentStartSample) {
    return { error: `capture content start ${content.startSample} differs from take.contentStartSample ${take.contentStartSample}` };
  }
  return { start: take.contentStartSample - take.wavStartSample, frames: content.endSample - content.startSample };
}

/**
 * The null of b against a over a's content interval, per channel. A take is { error, log, wav: { sampleRate, channels,
 * frames, samples } } with interleaved samples; `error` (or null) says why it could not be read.
 */
export function nullOf(a, b) {
  const fail = (reason) => ({ pass: false, reason, channels: [], worstNullDb: null });
  if (a.error) return fail(`a: ${a.error}`);
  if (b.error) return fail(`b: ${b.error}`);
  const al = alignmentOf(a.log);
  const bl = alignmentOf(b.log);
  if (al.error) return fail(`a: ${al.error}`);
  if (bl.error) return fail(`b: ${bl.error}`);
  const { frames } = al;
  if (frames <= 0) return fail(`empty content interval (${frames} frames)`);
  if (bl.frames < frames) return fail(`b's content is shorter: a ${frames} frames, b ${bl.frames}`);
  if (a.wav.channels !== b.wav.channels) return fail(`channel counts differ: a ${a.wav.channels}, b ${b.wav.channels}`);
  if (a.wav.sampleRate !== b.wav.sampleRate) return fail(`sample rates differ: a ${a.wav.sampleRate}, b ${b.wav.sampleRate}`);
  for (const [name, wav, { start }] of [['a', a.wav, al], ['b', b.wav, bl]]) {
    if (start < 0 || start + frames > wav.frames) {
      return fail(`${name}: content [${start}, ${start + frames}) lies outside the WAV's ${wav.frames} frames`);
    }
  }

  const count = a.wav.channels;
  const channels = [];
  for (let c = 0; c < count; ++c) {
    let sumA = 0;
    let sumD = 0;
    for (let i = 0; i < frames; ++i) {
      const x = a.wav.samples[(al.start + i) * count + c];
      const y = b.wav.samples[(bl.start + i) * count + c];
      sumA += x * x;
      sumD += (x - y) * (x - y);
    }
    const rmsA = Math.sqrt(sumA / frames);
    const rmsD = Math.sqrt(sumD / frames);
    const rmsADbfs = rmsA > 0 && Number.isFinite(rmsA) ? 20 * Math.log10(rmsA) : null;
    const floorOk = rmsADbfs !== null && rmsADbfs >= FLOOR_DBFS;
    const exactNull = floorOk && rmsD === 0;
    const nullDb = floorOk && !exactNull ? 20 * Math.log10(rmsD / rmsA) : null;
    const pass = floorOk && (exactNull || nullDb <= NULL_BAR_DB); // a NaN is no pass
    const shown = rmsADbfs === null ? 'is 0 or not finite' : `${rmsADbfs.toFixed(2)} dBFS`;
    channels.push({ channel: c, rmsADbfs, nullDb, exactNull, pass,
      refused: floorOk ? null : `channel ${c}: rms(a) ${shown}, below the ${FLOOR_DBFS} dBFS floor` });
  }
  const measured = channels.filter((c) => c.nullDb !== null).map((c) => c.nullDb);
  const failed = channels.find((c) => !c.pass);
  return {
    pass: failed === undefined,
    reason: failed === undefined ? null : failed.refused ?? `channel ${failed.channel} does not null at ${NULL_BAR_DB} dB`,
    frames, alignment: { a: al.start, b: bl.start }, channels,
    worstNullDb: measured.length > 0 ? Math.max(...measured) : null,
  };
}

// ---- the inputs -------------------------------------------------------------------------------------------------------

// takes.json, its format and version first. Throws the reason of a refusal.
function readTakes() {
  let value;
  try {
    value = JSON.parse(fs.readFileSync(abs(TAKES), 'utf8'));
  } catch (err) {
    throw new Error(`${TAKES}: ${errText(err)} (lane-c12.mjs writes it after its runs)`);
  }
  if (value?.format !== TAKES_FORMAT || value.version !== TAKES_VERSION) {
    throw new Error(`${TAKES}: format ${JSON.stringify(value?.format)} version ${JSON.stringify(value?.version)}, `
      + `this script reads ${TAKES_FORMAT} version ${TAKES_VERSION}`);
  }
  if (!Array.isArray(value.runs)) throw new Error(`${TAKES}: no runs array`);
  for (const r of value.runs) {
    const segmentsOk = Array.isArray(r?.segments)
      && r.segments.every((s) => ['segmentId', 'log', 'wav', 'wavSha256'].every((m) => typeof s?.[m] === 'string'));
    if (typeof r?.label !== 'string' || !PLAN.some((p) => p.project === r.project) || !GROUPS.includes(r.group) || !segmentsOk) {
      throw new Error(`${TAKES}: a run lacks a valid label, project, group or segment (${JSON.stringify(r).slice(0, 200)})`);
    }
  }
  return value.runs;
}

function readLog(file, readExecutionLog) {
  try {
    return readExecutionLog(fs.readFileSync(abs(file), 'utf8'));
  } catch (err) {
    throw new Error(`${file}: ${errText(err)}`);
  }
}

// One take for nullOf. The WAV copy's SHA-256 must be the one lane C12 recorded.
async function loadTake(segment, log, readWav) {
  if (!fs.existsSync(segment.wav)) return { log, error: `WAV copy missing: ${segment.wav}` };
  if (sha256File(segment.wav) !== segment.wavSha256) {
    return { log, error: `WAV copy ${segment.wav} differs from the SHA-256 lane C12 recorded` };
  }
  const r = await readWav(segment.wav);
  return r.ok ? { log, wav: r.wav, error: null } : { log, error: `WAV refused: ${r.reason}` };
}

// ---- main -------------------------------------------------------------------------------------------------------------

async function main(argv) {
  if (argv.length !== 0) {
    console.log(`null: refused: unexpected argument "${argv[0]}" (usage: node ${SCRIPT}, no arguments)`);
    return 2;
  }
  const record = {
    script: SCRIPT, startedAt: new Date().toISOString(), barDb: NULL_BAR_DB, floorDbfs: FLOOR_DBFS,
    form: "20*log10(rms(a - b) / rms(a)) per channel over a's content, aligned at contentStartSample; worst channel",
    comparisons: [], summary: {},
  };
  const finish = (lastLine) => {
    record.finishedAt = new Date().toISOString();
    record.lastLine = lastLine;
    writeJson(`${OUT}/null.json`, record);
    console.log(lastLine);
  };

  let runs;
  let readWav;
  const logs = new Map(); // segment entry of takes.json -> its execution log
  try {
    runs = readTakes();
    const { readExecutionLog } = await import(pathToFileURL(path.join(APP_DIR, 'src/engine/execution-log.ts')).href);
    ({ readWav } = await import(pathToFileURL(path.join(APP_DIR, 'src/capture/wav.ts')).href));
    for (const segment of runs.flatMap((r) => r.segments)) logs.set(segment, readLog(segment.log, readExecutionLog));
  } catch (err) {
    record.refused = errText(err);
    finish(`null: refused: ${record.refused}`);
    return 2;
  }

  const { pairs, problems } = planComparisons(runs);
  for (const { sc, project, segmentId, a, b } of pairs) {
    const result = nullOf(await loadTake(a.segment, logs.get(a.segment), readWav),
      await loadTake(b.segment, logs.get(b.segment), readWav));
    record.comparisons.push({ sc, project, segmentId, a: a.run.label, b: b.run.label, ...result });
    const exact = result.channels.some((c) => c.exactNull) ? 'exact' : 'n/a';
    const worst = result.worstNullDb === null ? exact : `${result.worstNullDb.toFixed(2)} dB`;
    console.log(`${result.pass ? 'PASS' : 'FAIL'} ${sc} ${project} ${segmentId} ${b.run.label} vs ${a.run.label}: worst ${worst}`
      + `${result.pass ? '' : ` (${result.reason})`}`);
  }

  for (const { sc, project } of PLAN) {
    const rows = record.comparisons.filter((c) => c.sc === sc);
    const mine = problems.filter((p) => p.sc === sc).map((p) => p.text);
    const passed = rows.filter((r) => r.pass).length;
    record.summary[`${sc} ${project}`] = { pass: mine.length === 0 && rows.length > 0 && passed === rows.length,
      comparisons: rows.length, passed, problems: mine };
    for (const text of mine) console.log(`FAIL ${sc} ${project}: ${text}`);
  }
  const failed = Object.entries(record.summary).filter(([, s]) => !s.pass).map(([key]) => key);
  const passedRows = record.comparisons.filter((r) => r.pass).length;
  const score = `${passedRows}/${record.comparisons.length} comparisons`;
  record.pass = failed.length === 0;
  console.log(`record ${OUT}/null.json`);
  finish(record.pass ? `null: PASS ${score}` : `null: FAIL ${failed.join(', ')} (${score} passed)`);
  return record.pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
