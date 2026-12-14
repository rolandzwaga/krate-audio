// Lane L5: timing readings, alone (specs/krate-demo-phase1, task T050; plan §10 row L5, §3.10; FR-022, FR-060,
// FR-064; SC-029). A main-loop lane: no agent runs it without --dry-run.
//
//   node specs/krate-demo-phase1/evidence/lane-l5-timing.js [--dry-run]
//
// Real run (plan §3.10's six steps):
//   1. prints the plan;
//   2. the user confirms that no build, gate, agent lane or other heavy program runs, and leaves the machine idle;
//   3. records `tasklist` and the FR-013 listings with the Krate module processes; settles 20 s;
//   4. runs the headless p1-02-pacing.json (60 s) through the probe driver, then ipc-probe.mjs --mode timing with
//      KRATE_DEMO_L5=1;
//   5. takes the after listings;
//   6. writes the P1-02 lateness figures and env.json under specs/krate-demo/probes/records/L5/P1-02/ (P1-20 is written
//      by ipc-probe.mjs under records/L5/P1-20/) and specs/krate-demo-phase1/evidence/records/l5.md.
// The driver's raw output (run.json, the per-block spike log of about 11,000 lines) goes to F:/tmp/krate-demo-probes/
// L5/P1-02 through --out: the log is over 1 MB (plan §3.9) and the spike marks each block line "provisional"
// (thread_log.cpp), while no figure under records/L5/ may carry that word (task T050, check-records rule 8).
// The record names each raw file's path, size and SHA-256 (DS4).
//
// --dry-run imports every module the lane uses, validates the step file (allowPause: true), checks that the spike exe,
// the Profundum bundle and the two probe programs exist, prints the plan and exits 0 (1 if a path is missing). It
// spawns nothing and writes nothing.
'use strict';

const { spawn, execFileSync } = require('node:child_process');
const crypto = require('node:crypto');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const lane = require('./lane-common.js');

const { repoRoot } = lane;
const PROBES = path.join(repoRoot, 'apps', 'krate-demo', 'probes');
const DRIVER = path.join(PROBES, 'driver', 'probe-driver.mjs');
const LAUNCH_ENV = path.join(PROBES, 'driver', 'launch-env.mjs');
const IPC_PROBE = path.join(PROBES, 'ipc', 'ipc-probe.mjs');
const STEPS = path.join(PROBES, 'host-spike', 'steps', 'p1-02-pacing.json');

const RECORDS_L5 = 'specs/krate-demo/probes/records/L5';
const P1_02_RECORD = `${RECORDS_L5}/P1-02`;
const P1_20_RECORD = `${RECORDS_L5}/P1-20`;
const LANE_RECORD = 'specs/krate-demo-phase1/evidence/records/l5.md';
const P1_02_RAW = 'F:/tmp/krate-demo-probes/L5/P1-02';
const SETTLE_MS = 20_000; // plan §10 row L5 (the repo's run-cpu-tests.js settle practice)

const rel = (p) => path.relative(repoRoot, p).split(path.sep).join('/');
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

function plan(spike, stepsJson) {
  const driverArgs = [rel(DRIVER), '--steps', rel(STEPS), '--record', 'L5/P1-02', '--out', P1_02_RAW];
  const ipcArgs = [rel(IPC_PROBE), '--mode', 'timing', '--record', P1_20_RECORD];
  return {
    driverArgs,
    ipcArgs,
    lines: [
      'Lane L5: timing readings, alone (about 4 min). No window opens.',
      '  1. You confirm that no build, gate, agent lane or other heavy program runs, and leave the machine idle.',
      `  2. tasklist -> ${RECORDS_L5}/tasklist.csv; FR-013 listings and Krate module processes before.`,
      `  3. Settle ${SETTLE_MS / 1000} s.`,
      `  4. node ${driverArgs.join(' ')}`,
      `     (${stepsJson.plugin}, ${stepsJson.module}, 60 s headless pacing; spike ${spike})`,
      `  5. KRATE_DEMO_L5=1 node ${ipcArgs.join(' ')}`,
      '  6. FR-013 listings after; P1-02 lateness figures (median, p99, max, late blocks) and env.json under',
      `     ${P1_02_RECORD}/; ${LANE_RECORD}.`,
    ],
  };
}

/** Imports and checks for both modes. -> { stepsJson, spike, missing[] } */
async function prepare() {
  const driver = await import(pathToFileURL(DRIVER).href);
  await import(pathToFileURL(LAUNCH_ENV).href);
  const stepsJson = JSON.parse(fs.readFileSync(STEPS, 'utf8'));
  driver.validateSteps(stepsJson, { allowPause: true });
  if ((stepsJson.mode ?? 'headless') !== 'headless') throw new Error(`${rel(STEPS)} is not headless`);
  const spike = lane.spikeExe();
  const bundle = path.resolve(repoRoot, stepsJson.module);
  const missing = [
    ['spike exe', spike],
    ['Profundum bundle', bundle],
    ['probe driver', DRIVER],
    ['ipc probe', IPC_PROBE],
  ].filter(([, p]) => !fs.existsSync(p)).map(([what, p]) => `${what}: ${p}`);
  return { stepsJson, spike, bundle, missing };
}

/** Runs `node <args>` from the repo root, echoing its output. -> { code, stdoutTail[] } */
function runNode(args, env) {
  return new Promise((resolve, reject) => {
    const child = spawn(process.execPath, args, { cwd: repoRoot, env, stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true });
    let out = '';
    child.stdout.on('data', (d) => { process.stdout.write(d); out += d; });
    child.stderr.on('data', (d) => { process.stderr.write(d); out += d; });
    child.once('error', reject);
    child.once('close', (code) => resolve({ code, stdoutTail: out.trimEnd().split(/\r?\n/).slice(-40) }));
  });
}

const sha256File = (file) => crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
const fileRef = (file) => (fs.existsSync(file)
  ? { path: file, size: fs.statSync(file).size, sha256: sha256File(file) }
  : { path: file, absent: true });

/** Nearest-rank percentile of an ascending array. */
const percentile = (sorted, p) => sorted[Math.max(0, Math.ceil(p * sorted.length) - 1)];

/** P1-02 figures from the driver's run.json and the spike's per-block log lines. */
function p102Figures(runJson, logFile) {
  const stats = [...(runJson.records ?? [])].reverse()
    .find((r) => r.kind === 'call' && r.method === 'process_stats')?.result ?? {};
  const lateness = [];
  let dropped = 0;
  for (const line of fs.readFileSync(logFile, 'utf8').split(/\r?\n/)) {
    if (line === '') continue;
    const entry = JSON.parse(line);
    if (entry.event === 'block') lateness.push(BigInt(entry.latenessNs));
    else if (entry.event === 'records_dropped') dropped = entry.total;
  }
  lateness.sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
  const ns = (v) => (v === undefined ? null : Number(v));
  return {
    blocks: stats.blocks ?? null,
    samples: stats.samples ?? null,
    wavFrames: stats.wavFrames ?? null,
    wavFramesEqualsBlocksTimes256: stats.blocks !== undefined && stats.wavFrames === stats.blocks * 256,
    ringOverflow: stats.ringOverflow ?? null,
    droppedLogRecords: stats.droppedRecords ?? dropped,
    // The spike's count of blocks whose due time had passed when the audio thread reached them (process_loop.cpp).
    lateBlocks: stats.lateBlocksProvisional ?? null,
    latenessBlocksLogged: lateness.length,
    latenessMedianNs: ns(percentile(lateness, 0.5)),
    latenessP99Ns: ns(percentile(lateness, 0.99)),
    latenessMaxNs: ns(lateness[lateness.length - 1]),
  };
}

/** FR-006 sub-fields of the P1-02 run. */
function envFields(runJson, stepsJson, spike, bundle) {
  const loadResult = (runJson.records ?? []).find((r) => r.kind === 'call' && r.method === 'load')?.result ?? {};
  const binary = path.join(bundle, 'Contents', 'x86_64-win', path.basename(bundle));
  const stat = (p) => (fs.existsSync(p) ? { path: p, size: fs.statSync(p).size, mtime: fs.statSync(p).mtime.toISOString() } : { path: p, absent: true });
  return {
    gitHead: execFileSync('git', ['rev-parse', 'HEAD'], { cwd: repoRoot, encoding: 'utf8' }).trim(),
    module: stat(binary),
    classId: stepsJson.uid ?? null,
    pluginVersion: loadResult.classInfo?.version ?? null,
    windowsBuild: os.release(),
    node: process.version,
    spikeExe: stat(spike),
  };
}

/** Every line under records/L5/ that holds the word "provisional" (none may: task T050). */
function provisionalHits(dir) {
  const hits = [];
  const walk = (d) => {
    if (!fs.existsSync(d)) return;
    for (const e of fs.readdirSync(d, { withFileTypes: true })) {
      const p = path.join(d, e.name);
      if (e.isDirectory()) walk(p);
      else fs.readFileSync(p, 'utf8').split(/\r?\n/).forEach((l, i) => {
        if (/provisional/i.test(l)) hits.push(`${rel(p)}:${i + 1}`);
      });
    }
  };
  walk(dir);
  return hits;
}

async function main(argv) {
  const { dryRun } = lane.parseLaneArgs(argv);
  const { stepsJson, spike, bundle, missing } = await prepare();
  const { driverArgs, ipcArgs, lines } = plan(spike, stepsJson);
  for (const l of lines) console.log(l);
  if (missing.length > 0) {
    console.log(`Missing, so the lane cannot run:\n  ${missing.join('\n  ')}`);
    return 1;
  }
  if (dryRun) {
    console.log(`Dry run: modules imported, ${rel(STEPS)} validated, every path present. Nothing spawned.`);
    return 0;
  }

  // Step 2.
  await lane.confirmOrExit('Is nothing else running (no build, gate, agent lane or heavy program), and will you leave the machine idle for about 4 minutes?');
  const confirmedAt = new Date().toISOString();

  // Step 3.
  const tasklist = execFileSync('tasklist', ['/fo', 'csv', '/nh'], { encoding: 'utf8', windowsHide: true });
  lane.writeRecord(`${RECORDS_L5}/tasklist.csv`, tasklist);
  const before = await lane.listingsBefore();
  console.log(`Settling ${SETTLE_MS / 1000} s ...`);
  await sleep(SETTLE_MS);

  // Step 4.
  const childEnv = { ...process.env, KRATE_DEMO_SPIKE_EXE: spike };
  const driverRun = await runNode(driverArgs, childEnv);
  const ipcRun = await runNode(ipcArgs, { ...childEnv, KRATE_DEMO_L5: '1' });

  // Step 5.
  const after = await lane.listingsAfter(before);
  lane.writeRecord(`${RECORDS_L5}/listings.json`, { before, after });

  // Step 6.
  const runFile = path.join(P1_02_RAW, 'run.json');
  const logFile = path.join(P1_02_RAW, 'spike-log.jsonl');
  const failures = [];
  let figures = null;
  if (fs.existsSync(runFile) && fs.existsSync(logFile)) {
    const runJson = JSON.parse(fs.readFileSync(runFile, 'utf8'));
    figures = p102Figures(runJson, logFile);
    const command = fs.readFileSync(path.join(P1_02_RAW, 'command.txt'), 'utf8');
    lane.writeRecord(`${P1_02_RECORD}/command.txt`, command);
    lane.writeRecord(`${P1_02_RECORD}/env.json`, envFields(runJson, stepsJson, spike, bundle));
    lane.writeRecord(`${P1_02_RECORD}/result.json`, {
      lane: 'L5',
      steps: rel(STEPS),
      runOk: runJson.ok === true,
      probeRootRemoved: runJson.probeRootRemoved ?? null,
      figures,
      raw: [runFile, logFile, path.join(P1_02_RAW, 'spike-stderr.txt'), 'F:/tmp/krate-demo-probes/P1-02/run.wav'].map(fileRef),
    });
  } else {
    failures.push(`P1-02: no run.json or spike-log.jsonl under ${P1_02_RAW}`);
  }
  if (driverRun.code !== 0) failures.push(`P1-02: probe driver exited ${driverRun.code}`);
  if (ipcRun.code !== 0) failures.push(`P1-20: ipc-probe.mjs exited ${ipcRun.code}`);
  if (after.outcome === 'changed') failures.push('FR-013: a protected root changed');
  const hits = provisionalHits(path.join(repoRoot, RECORDS_L5));
  if (hits.length > 0) failures.push(`records/L5/ holds "provisional" at ${hits.join(', ')}`);

  const p120Files = fs.existsSync(path.join(repoRoot, P1_20_RECORD))
    ? fs.readdirSync(path.join(repoRoot, P1_20_RECORD)).sort() : [];
  const md = [
    '# Lane L5: timing readings, alone',
    '',
    `- **Confirmed by the user** (nothing else running, machine idle): ${confirmedAt}`,
    `- **Processes at the start:** \`${RECORDS_L5}/tasklist.csv\` (${tasklist.trimEnd().split(/\r?\n/).length} rows)`,
    `- **Settle:** ${SETTLE_MS / 1000} s`,
    `- **FR-013 listings:** \`${RECORDS_L5}/listings.json\`, outcome **${after.outcome}**; Krate module processes before: ${before.processes.length}, after: ${after.processes.length}`,
    '',
    '## P1-02 lateness (60 s headless pacing)',
    '',
    `- **Command:** \`node ${driverArgs.join(' ')}\`, exit ${driverRun.code}`,
    `- **Record:** \`${P1_02_RECORD}/result.json\`, \`env.json\`, \`command.txt\`; raw output under \`${P1_02_RAW}\``,
    '',
    '```json',
    JSON.stringify(figures, null, 2),
    '```',
    '',
    '## P1-20 round-trip times',
    '',
    `- **Command:** \`KRATE_DEMO_L5=1 node ${ipcArgs.join(' ')}\`, exit ${ipcRun.code}`,
    `- **Record:** \`${P1_20_RECORD}/\`: ${p120Files.length > 0 ? p120Files.map((f) => `\`${f}\``).join(', ') : 'no file'}`,
    '',
    '```text',
    ...ipcRun.stdoutTail,
    '```',
    '',
    '## Verdict',
    '',
    failures.length === 0 ? 'Every step completed.' : failures.map((f) => `- ${f}`).join('\n'),
    '',
  ].join('\n');
  lane.writeRecord(LANE_RECORD, md);
  console.log(`Wrote ${LANE_RECORD}.`);
  for (const f of failures) console.log(`FAILED: ${f}`);
  return failures.length === 0 ? 0 : 1;
}

main(process.argv.slice(2)).then(
  (code) => { process.exitCode = code; },
  (err) => { console.error(err.message); process.exitCode = 2; },
);
