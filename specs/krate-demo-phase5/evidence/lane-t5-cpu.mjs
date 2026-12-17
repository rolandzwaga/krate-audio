// lane-t5-cpu.mjs -- lane T5, SC-019: the realtime pacing bound (DS7) timed alone, on the fixture and on the build-tree
// Profundum (specs/krate-demo-phase5 tasks.md T021; spec "Lane T5" steps (1) to (3) and SC-019; plan §10 row T5; FR-134,
// DS7). Record P5-01. Run by the main loop only, alone, on an idle machine; never by an agent.
// Reads no stdin, asks nothing, opens no socket, installs nothing (build/krate-demo-probes has both install switches OFF,
// checked before anything is launched; nothing is ever built in build/windows-x64-release).
//
// CLI: node specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs
//
// Steps, in order:
//   1. Preconditions, before anything is launched: busyMachine() is empty; cmake and pwsh answer; the phase tree's
//      CMakeCache.txt has VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF and VSTWORK_INSTALL_PRESETS:BOOL=OFF (checkInstallsOff);
//      records/lane-p5/result.json exists and names the current HEAD and the SHA-256 of the build-tree Profundum binary
//      (the Profundum half needs lane P5's bundle), else "run lane P5 first".
//   2. node tools/run-cpu-tests.js --check --no-long --bin build/krate-demo-probes/bin/Release --base <phaseBase()>
//      krate_demo_host_tests. On STALE or NOT BUILT: one capped build of krate_demo_host_tests alone in the phase tree
//      (-- -m:2 /nr:false), then --check again; a second failure ends the lane non-zero.
//   3. The fixture case KrateDemoHost_RealtimePacingBound: node tools/run-cpu-tests.js --no-long --bin <tree>/bin/Release
//      --base <phase base> krate_demo_host_tests, alone. If its output says "SKIP krate_demo_host_tests (no timing case
//      affected", the Phase 3 PD14 fallback (specs/krate-demo-phase3/evidence/lanes.md:40): pwsh -NoProfile -File
//      tools/pin-perf-cores.ps1 -Exe <tree>/bin/Release/krate_demo_host_tests.exe -InputFile <file holding the case>.
//   4. A 20 s settle (tasks.md T021, plan §10 row T5), then the Profundum case KrateDemoHostProfundum_RealtimePacingBound
//      through the same pin-perf-cores.ps1 route with KRATE_DEMO_PROFUNDUM_VST3 = <tree>/VST3/Release/Profundum.vst3.
//   Each case counts as run only when its route selected it and its `P5-01-RESULT {json}` line (T031) is in the output
//   (a case that did not run is a fail, never a pass). A case passes when it ran, its route exited 0 (the case asserts
//   DS7's bars itself, T031) and its record does not say `pass: false`. A failed case waits until busyMachine() has been
//   empty for 60 s and is re-run once; a bar is never relaxed. The lane fails unless both cases ran and passed.
//   5. records/lane-t5/result.json and the P5-01 entry of specs/krate-demo/probes/results.md (Question, Procedure,
//      Environment, Records, Result, Answer; an existing P5-01 entry is replaced, never duplicated). Both are written
//      whenever step 3 was reached, so a fail is recorded too.
//
// Additions to the task's command lines, with reasons:
//   - SKIP at --check: run-cpu-tests.js skips the suite before its stale check (run-cpu-tests.js:182 then :189-197), so
//     freshness is unproven; the lane then runs the same one capped build and --check again (Phase 3 lane T precedent,
//     specs/krate-demo-phase3/evidence/lane-t-timing.mjs header).
//   - Hidden cases and the runner's filter: Catch2 selects a hidden case when a required tag pattern matches it
//     (build/krate-demo-probes/_deps/catch2-src/src/catch2/catch_test_spec.cpp:62-75: `should_use = true` for any
//     required pattern), so the runner's `[performance]~[long]~[vorago-sweep]` alternative (run-cpu-tests.js:82-83) can
//     select the hidden `[.][krate-demo-host-profundum][performance]` case, which the spec (FR-134) says it never
//     selects. --check writes the selection to f:/tmp/cpu_krate_demo_host_tests.cases (run-cpu-tests.js:183-184, before
//     the CHECK_ONLY exit at :199). When that selection names the Profundum case (or no selection file exists: a
//     build-wide reach runs the whole filter, run-cpu-tests.js:178, :212), the runner route would run it without
//     KRATE_DEMO_PROFUNDUM_VST3 and back-to-back with the fixture case, so the lane times the fixture case through the
//     PD14 route instead (the same pin-perf-cores.ps1 call the runner makes on Windows, run-cpu-tests.js:209-212, with
//     only the fixture case in the input file) and records why.
//   - The build runs with _CL_=/MP6 beside -m:2 (Phase 3 tasks.md T121 ruling 2: an unbounded /MP ran out of compiler
//     heap here), and after a build the lane waits for 60 s of idle before timing (root CLAUDE.md: not back-to-back).
//   - Each idle wait gives up after 30 min (the lane ends non-zero naming the last busy process).
//
// Writes (records/lane-t5/, from this run only; earlier files there are removed first):
//   result.json              lane result: environment, checks, builds, per case its attempts and parsed P5-01-RESULT
//   lane-t5-<step>.log       the full output of every command the lane ran
//   specs/krate-demo/probes/results.md, section P5-01
//
// Exit codes: 0 both cases ran and passed; 1 a requirement failed (the last line names it); 2 refused: a busy machine,
// a missing tool, a tree with installs not OFF, or no lane P5 record for HEAD (nothing launched).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  busyMachine, checkInstallsOff, headCommit, PHASE_TREE, phaseBase, RECORDS_DIR, REPO_ROOT, requireTool, sha256File,
  writeJson,
} from './lane-common.mjs';

const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const TREE = PHASE_TREE;
const BIN = `${TREE}/bin/Release`;
const SUITE = 'krate_demo_host_tests';
const EXE = `${BIN}/${SUITE}.exe`;
const FIXTURE_CASE = 'KrateDemoHost_RealtimePacingBound';
const PROFUNDUM_CASE = 'KrateDemoHostProfundum_RealtimePacingBound';
const PROFUNDUM_BUNDLE = `${TREE}/VST3/Release/Profundum.vst3`;
const PROFUNDUM_BINARY = `${PROFUNDUM_BUNDLE}/Contents/x86_64-win/Profundum.vst3`;
const RESULT_PREFIX = 'P5-01-RESULT ';
const SKIP_MARK = `SKIP ${SUITE} (no timing case affected`;
const RUNNER_LOG = `f:/tmp/cpu_${SUITE}.log`;       // run-cpu-tests.js:215 writes the suite's full output here
const RUNNER_CASES = `f:/tmp/cpu_${SUITE}.cases`;   // run-cpu-tests.js:183 writes the selected case names here
const SETTLE_MS = 20000;
const IDLE_MS = 60000;
const IDLE_POLL_MS = 15000;
const IDLE_GIVE_UP_MS = 30 * 60000;
// DS7's bars as ruled 2026-12-17 (spec DS7, SC-019; tasks.md T031): carried into the record, asserted by the cases.
const BARS = { medianLatenessMs: 1, p99LatenessMs: 20, maxLatenessMs: 50, lastBlockLatenessMs: 50, skippedBlocks: 0,
  blocks: 11250, seconds: 60, sampleRate: 48000, blockSize: 256, pacing: 'realtime' };

const RECORD_DIR = path.join(REPO_ROOT, RECORDS_DIR, 'lane-t5');
const RESULT_FILE = path.join(RECORD_DIR, 'result.json');
const P5_RECORD = path.join(REPO_ROOT, RECORDS_DIR, 'lane-p5', 'result.json');
const RESULTS_MD = path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'results.md');

const lane = {
  script: 'specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs',
  task: 'T021',
  probe: 'P5-01',
  covers: ['SC-019', 'FR-134', 'DS7'],
  tree: TREE,
  bars: BARS,
  startedAt: new Date().toISOString(),
  pass: false,
  failedStep: null,
  reason: null,
  environment: {},
  checks: [],
  builds: [],
  idleWaits: [],
  settles: [],
  cases: {
    [FIXTURE_CASE]: { attempts: [], pass: false },
    [PROFUNDUM_CASE]: { attempts: [], pass: false },
  },
};
const t0 = Date.now();
let timingReached = false;
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const say = (line) => console.log(line);

function sleep(ms) {
  Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, ms);
}

function refuse(reason) {
  say(`LANE-T5 REFUSED: ${reason}; nothing launched`);
  process.exit(2);
}

function finish(code, failedStep = null, reason = null) {
  lane.pass = code === 0;
  lane.failedStep = failedStep;
  lane.reason = reason;
  lane.casesRun = Object.entries(lane.cases).filter(([, c]) => c.attempts.some((a) => a.caseRan)).map(([n]) => n);
  lane.wallClockS = (Date.now() - t0) / 1000;
  lane.finishedAt = new Date().toISOString();
  writeJson(RESULT_FILE, lane);
  if (timingReached) writeResultsEntry();
  say(`cases run: ${lane.casesRun.length ? lane.casesRun.join(', ') : '(none)'}`);
  say(code === 0
    ? `LANE-T5 PASS: ${FIXTURE_CASE}, ${PROFUNDUM_CASE} | records ${rel(RECORD_DIR)}`
    : `LANE-T5 FAIL at ${failedStep}: ${reason} | records ${rel(RECORD_DIR)}`);
  process.exit(code);
}

// Runs one command (no shell, cwd = repo root), its output written to records/lane-t5/lane-t5-<name>.log as it
// arrives; resolves with the exit code, the whole output and the wall clock.
function runToLog(name, cmd, args, env = process.env) {
  const log = path.join(RECORD_DIR, `lane-t5-${name}.log`);
  return new Promise((resolve) => {
    const fd = fs.openSync(log, 'w');
    fs.writeSync(fd, `> "${cmd}" ${args.map((a) => (/[\s"]/.test(a) ? JSON.stringify(a) : a)).join(' ')}\n`);
    const started = Date.now();
    const child = spawn(cmd, args, { cwd: REPO_ROOT, env, windowsHide: true });
    let output = '';
    const onData = (d) => {
      fs.writeSync(fd, d);
      output += d.toString('utf8');
    };
    child.stdout.on('data', onData);
    child.stderr.on('data', onData);
    let settled = false;
    const done = (rc) => {
      if (settled) return;
      settled = true;
      fs.writeSync(fd, `\nEXIT=${rc}\n`);
      fs.closeSync(fd);
      resolve({ rc, output, log: rel(log), wallS: (Date.now() - started) / 1000 });
    };
    child.on('close', done);
    child.on('error', (err) => { output += `${err}\n`; fs.writeSync(fd, `${err}\n`); done(-1); });
  });
}

// Waits until busyMachine() has been empty for IDLE_MS (a busy poll restarts the count). Returns null once idle, or the
// last busy process when IDLE_GIVE_UP_MS passed first.
function waitForIdle(why) {
  const started = Date.now();
  let idleSince = null;
  let lastBusy = null;
  say(`idle wait (${why}): ${IDLE_MS / 1000} s with nothing busy`);
  for (;;) {
    const pollStart = Date.now();
    let busy;
    try {
      busy = busyMachine();
    } catch (err) {
      finish(1, 'idle', `the process list could not be read (${err.message})`);
    }
    if (busy) {
      idleSince = null;
      lastBusy = busy;
    } else if (idleSince === null) {
      idleSince = pollStart;
    }
    if (idleSince !== null && Date.now() - idleSince >= IDLE_MS) break;
    if (Date.now() - started >= IDLE_GIVE_UP_MS) {
      lane.idleWaits.push({ why, waitedS: (Date.now() - started) / 1000, idle: false, lastBusy });
      return lastBusy ?? 'the machine never stayed idle';
    }
    sleep(IDLE_POLL_MS);
  }
  lane.idleWaits.push({ why, waitedS: (Date.now() - started) / 1000, idle: true, lastBusy });
  return null;
}

// The suite's verdict line of a run-cpu-tests.js --check run: READY, STALE, NOT BUILT, SKIP, or null.
function checkVerdict(output) {
  for (const line of output.split(/\r?\n/)) {
    if (line.startsWith(`READY ${SUITE}`)) return 'READY';
    if (line.startsWith(`STALE ${SUITE}`)) return 'STALE';
    if (line.startsWith(`NOT BUILT ${SUITE}`)) return 'NOT BUILT';
    if (line.startsWith(`SKIP ${SUITE}`)) return 'SKIP';
  }
  return null;
}

// The case names of a Catch2 -f file in run-cpu-tests.js:147's specLine form ("name", '\' escapes), or null.
function readCaseFile(file) {
  if (!fs.existsSync(file)) return null;
  return fs.readFileSync(file, 'utf8').split(/\r?\n/).map((l) => l.trim()).filter(Boolean)
    .map((l) => l.replace(/^"(.*)"$/, '$1').replace(/\\(.)/g, '$1'));
}

const specLine = (name) => `"${name.replace(/[\\",]/g, (c) => `\\${c}`)}"`;

function checkArgs() {
  return ['tools/run-cpu-tests.js', '--check', '--no-long', '--bin', BIN, '--base', lane.environment.phaseBase, SUITE];
}
function runArgs() {
  return ['tools/run-cpu-tests.js', '--no-long', '--bin', BIN, '--base', lane.environment.phaseBase, SUITE];
}
const BUILD_ARGS = ['--build', TREE, '--config', 'Release', '--target', SUITE, '--', '-m:2', '/nr:false'];

async function check(name) {
  fs.rmSync(RUNNER_CASES, { force: true });   // the selection read below is this check's own
  const args = checkArgs();
  const r = await runToLog(name, process.execPath, args);
  const verdict = checkVerdict(r.output);
  const selection = readCaseFile(RUNNER_CASES);
  lane.checks.push({ name, command: ['node', ...args], exit: r.rc, verdict, selection, log: r.log, wallS: r.wallS });
  say(`${name}: ${verdict ?? 'no verdict line'} (exit ${r.rc})${selection ? `; selection: ${selection.join(', ')}` : ''}`);
  return { ...r, verdict, selection };
}

async function build() {
  const r = await runToLog('build', CMAKE, BUILD_ARGS, { ...process.env, _CL_: '/MP6' });
  lane.builds.push({ command: [CMAKE, ...BUILD_ARGS], env: { _CL_: '/MP6' }, exit: r.rc, log: r.log, wallS: r.wallS });
  say(`build: exit ${r.rc} (${r.wallS.toFixed(0)} s)`);
  if (r.rc !== 0) finish(1, 'build', `cmake --build exited ${r.rc}; see ${r.log}`);
}

// Every P5-01-RESULT line of the output, parsed (a truncated line is not a record).
function parseResults(output) {
  const records = [];
  for (const raw of output.split(/\r?\n/)) {
    const at = raw.indexOf(RESULT_PREFIX);
    if (at < 0) continue;
    try {
      records.push(JSON.parse(raw.slice(at + RESULT_PREFIX.length).trim()));
    } catch {
      // not a record
    }
  }
  return records;
}

// The record of `name` among the parsed lines: the one whose `case` field names it; without a `case` field, the only
// line of a run whose route selected exactly that one case. Null when the case cannot be shown to have run.
function recordOf(name, records, selection) {
  const named = records.filter((r) => r && typeof r === 'object' && typeof r.case === 'string');
  if (named.length > 0) return named.filter((r) => r.case === name).pop() ?? null;
  if (selection && selection.length === 1 && selection[0] === name && records.length === 1) return records[0];
  return null;
}

// The PD14 route: pin-perf-cores.ps1 with an input file holding one case name (run-cpu-tests.js:147 form).
async function pinPerfCores(stepName, caseName, env) {
  const caseDir = fs.mkdtempSync(path.join(os.tmpdir(), 'lane-t5-'));
  const caseFile = path.join(caseDir, 'cases.txt');
  fs.writeFileSync(caseFile, `${specLine(caseName)}\n`);
  const args = ['-NoProfile', '-File', 'tools/pin-perf-cores.ps1', '-Exe', EXE, '-InputFile', caseFile];
  const r = await runToLog(stepName, 'pwsh', args, env);
  fs.rmSync(caseDir, { recursive: true, force: true });
  return { ...r, command: ['pwsh', ...args], caseFileContent: specLine(caseName), selection: [caseName] };
}

function judge(entry, caseName, output, exit, selection) {
  const records = parseResults(output);
  entry.resultLines = records.length;
  entry.selection = selection;
  entry.exit = exit;
  const pin = /^pin-perf-cores: .*$/m.exec(output);
  entry.pinLine = pin ? pin[0].trim() : null;
  const summary = output.split(/\r?\n/).map((l) => l.trim())
    .filter((l) => /^(All tests passed|test cases:)/.test(l)).pop();
  entry.catchSummary = summary ?? null;
  entry.record = recordOf(caseName, records, selection);
  entry.caseRan = entry.record !== null && (!Array.isArray(selection) || selection.includes(caseName));
  entry.failures = [];
  if (!entry.caseRan) entry.failures.push(`${caseName} did not run: its route did not select it or no P5-01-RESULT line is its own`);
  if (exit !== 0) entry.failures.push(`the run exited ${exit}`);
  if (entry.record && entry.record.pass === false) entry.failures.push('the case\'s record says pass: false');
  entry.pass = entry.failures.length === 0;
  entry.finishedAt = new Date().toISOString();
}

// Step 3, one attempt at the fixture case.
async function fixtureAttempt(n, runnerSelectsProfundum) {
  const entry = { attempt: n, startedAt: new Date().toISOString() };
  let output;
  let exit;
  let selection;
  if (runnerSelectsProfundum) {
    entry.route = 'pin-perf-cores (the runner\'s selection names the hidden Profundum case; see the header)';
  } else {
    fs.rmSync(RUNNER_LOG, { force: true });
    fs.rmSync(RUNNER_CASES, { force: true });
    const args = runArgs();
    const r = await runToLog(`fixture-${n}-run-cpu-tests`, process.execPath, args);
    entry.runCpuTests = { command: ['node', ...args], exit: r.rc, log: r.log, wallS: r.wallS };
    if (r.output.includes(SKIP_MARK)) {
      entry.route = 'pin-perf-cores fallback (the timing reach selected no case, PD14)';
    } else {
      entry.route = 'run-cpu-tests.js';
      output = r.output;
      exit = r.rc;
      selection = readCaseFile(RUNNER_CASES);
      if (fs.existsSync(RUNNER_LOG)) {
        const suiteLog = path.join(RECORD_DIR, `lane-t5-fixture-${n}-suite.log`);
        fs.copyFileSync(RUNNER_LOG, suiteLog);
        entry.runCpuTests.suiteLog = rel(suiteLog);
        output += `\n${fs.readFileSync(RUNNER_LOG, 'utf8')}`;
      } else {
        entry.runCpuTests.suiteLog = null;   // the suite never ran (STALE, NOT BUILT or a usage error)
      }
    }
  }
  if (output === undefined) {
    const env = { ...process.env };
    delete env.KRATE_DEMO_PROFUNDUM_VST3;
    const f = await pinPerfCores(`fixture-${n}-pin-perf-cores`, FIXTURE_CASE, env);
    entry.pinPerfCores = { command: f.command, caseFileContent: f.caseFileContent, exit: f.rc, log: f.log, wallS: f.wallS };
    output = f.output;
    exit = f.rc;
    selection = f.selection;
  }
  judge(entry, FIXTURE_CASE, output, exit, selection);
  lane.cases[FIXTURE_CASE].attempts.push(entry);
  say(`${FIXTURE_CASE} attempt ${n} (${entry.route}): ${entry.pass ? 'PASS' : `FAIL: ${entry.failures.join('; ')}`}`);
  return entry;
}

// Step 4, one attempt at the Profundum case.
async function profundumAttempt(n) {
  const entry = { attempt: n, startedAt: new Date().toISOString(), route: 'pin-perf-cores (PD14 route, FR-134)' };
  const bundle = path.join(REPO_ROOT, PROFUNDUM_BUNDLE);
  const f = await pinPerfCores(`profundum-${n}-pin-perf-cores`, PROFUNDUM_CASE,
    { ...process.env, KRATE_DEMO_PROFUNDUM_VST3: bundle });
  entry.pinPerfCores = { command: f.command, caseFileContent: f.caseFileContent, env: { KRATE_DEMO_PROFUNDUM_VST3: bundle },
    exit: f.rc, log: f.log, wallS: f.wallS };
  judge(entry, PROFUNDUM_CASE, f.output, f.rc, f.selection);
  lane.cases[PROFUNDUM_CASE].attempts.push(entry);
  say(`${PROFUNDUM_CASE} attempt ${n}: ${entry.pass ? 'PASS' : `FAIL: ${entry.failures.join('; ')}`}`);
  return entry;
}

async function runCase(caseName, attemptFn) {
  let result = await attemptFn(1);
  if (!result.pass) {
    const stillBusy = waitForIdle(`before the re-run of ${caseName}`);
    if (stillBusy) {
      lane.cases[caseName].pass = false;
      return `${caseName} attempt 1 failed (${result.failures.join('; ')}) and the machine did not idle for the re-run (${stillBusy})`;
    }
    result = await attemptFn(2);
  }
  lane.cases[caseName].pass = result.pass;
  return result.pass ? null : `${caseName} attempt ${result.attempt}: ${result.failures.join('; ')}`;
}

// ---- results.md, section P5-01 --------------------------------------------------------------------------------------

// "key = value" for every primitive of a record; an array of more than 16 values or of objects is summarised.
function flatten(value, prefix, out) {
  if (value === null || typeof value !== 'object') {
    out.push(`${prefix} = ${JSON.stringify(value)}`);
  } else if (Array.isArray(value)) {
    if (value.length <= 16 && value.every((v) => v === null || typeof v !== 'object')) {
      out.push(`${prefix} = ${JSON.stringify(value)}`);
    } else {
      out.push(`${prefix} = [${value.length} entries, in result.json]`);
    }
  } else {
    for (const [k, v] of Object.entries(value)) flatten(v, prefix ? `${prefix}.${k}` : k, out);
  }
  return out;
}

function lastAttempt(caseName) {
  const a = lane.cases[caseName].attempts;
  return a.length ? a[a.length - 1] : null;
}

function recordFileLine(file) {
  const text = fs.readFileSync(file, 'utf8');
  const lines = text.length === 0 ? 0 : text.split('\n').length - (text.endsWith('\n') ? 1 : 0);
  return `\`${rel(file)}\` (${lines} lines; SHA-256 ${sha256File(file)})`;
}

function caseResultLines(caseName) {
  const c = lane.cases[caseName];
  const lines = [];
  const attempts = c.attempts.map((a) => `attempt ${a.attempt} via ${a.route}: exit ${a.exit}, `
    + `${a.caseRan ? 'ran' : 'did not run'}, ${a.pass ? 'pass' : `fail (${a.failures.join('; ')})`}`
    + `${a.catchSummary ? `, Catch2 "${a.catchSummary}"` : ''}${a.pinLine ? `, "${a.pinLine}"` : ''}`);
  lines.push(`  - \`${caseName}\`: ${attempts.length ? attempts.join('; ') : 'not attempted'}.`);
  const last = lastAttempt(caseName);
  if (last && last.record) {
    lines.push(`    Figures of attempt ${last.attempt} (its \`P5-01-RESULT\` line, as printed): ${flatten(last.record, '', []).join(', ')}.`);
  }
  return lines;
}

function writeResultsEntry() {
  const env = lane.environment;
  const fx = lane.cases[FIXTURE_CASE];
  const pf = lane.cases[PROFUNDUM_CASE];
  const commands = [];
  for (const ch of lane.checks) commands.push(ch.command.join(' '));
  for (const b of lane.builds) commands.push(`"${b.command[0]}" ${b.command.slice(1).join(' ')} (_CL_=/MP6)`);
  for (const [, c] of Object.entries(lane.cases)) {
    for (const a of c.attempts) {
      if (a.runCpuTests) commands.push(a.runCpuTests.command.join(' '));
      if (a.pinPerfCores) {
        const envPart = a.pinPerfCores.env ? ` with KRATE_DEMO_PROFUNDUM_VST3=${a.pinPerfCores.env.KRATE_DEMO_PROFUNDUM_VST3}` : '';
        commands.push(`${a.pinPerfCores.command.slice(0, -1).join(' ')} <file: ${a.pinPerfCores.caseFileContent}>${envPart}`);
      }
    }
  }
  const recordFiles = [RESULT_FILE, ...fs.readdirSync(RECORD_DIR).filter((f) => /^lane-t5-.*\.log$/.test(f)).sort()
    .map((f) => path.join(RECORD_DIR, f))].filter((f) => fs.existsSync(f));
  const answer = lane.pass
    ? `Yes. Both 60 s realtime runs at 48 kHz / 256, the fixture and the build-tree Profundum, met DS7's bars (median block-start lateness <= ${BARS.medianLatenessMs} ms, p99 <= ${BARS.p99LatenessMs} ms, maximum <= ${BARS.maxLatenessMs} ms, last block <= ${BARS.lastBlockLatenessMs} ms, ${BARS.skippedBlocks} blocks skipped, ${BARS.blocks} blocks) on the idle machine.`
    : `No. ${lane.reason ?? 'The lane did not finish.'} SC-019 is not met by this run; the bars were not changed.`;
  const nl = '\n';
  const entry = [
    '### P5-01 — Realtime pacing bound (DS7, SC-019, FR-134)',
    `- **Question:** SC-019 (\`specs/krate-demo-phase5/spec.md\`, "SC-019") and DS7: does a 60 s \`realtime\` run at 48 kHz / 256 meet the ruled bars (median block-start lateness <= 1 ms, p99 <= 20 ms, maximum <= 50 ms, last-block lateness <= 50 ms, 0 blocks skipped, 11250 blocks), on the fixture (\`${FIXTURE_CASE}\`) and on the build-tree Profundum (\`${PROFUNDUM_CASE}\`)?`,
    '- **Procedure:** lane T5, run by the main loop alone on an idle machine (`specs/krate-demo-phase5/evidence/lanes.md`, "Lane T5"):',
    '  `node specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs`',
    `  which ran, in order: ${commands.map((c) => `\`${c}\``).join('; ')}${lane.settles.length ? `; a ${SETTLE_MS / 1000} s settle before the Profundum case` : ''}${lane.idleWaits.length ? `; idle waits: ${lane.idleWaits.map((w) => `${w.why} (${w.waitedS.toFixed(0)} s, ${w.idle ? 'idle' : 'gave up'})`).join(', ')}` : ''}. Each case's \`P5-01-RESULT\` line was parsed into \`${rel(RESULT_FILE)}\`.`,
    `- **Environment:** commit SHA: ${env.head}; phase base: ${env.phaseBase}; module: \`${EXE}\` (${env.exe?.bytes} bytes, mtime ${env.exe?.mtime}, SHA-256 ${env.exe?.sha256}); Profundum: \`${PROFUNDUM_BINARY}\` (${env.profundum?.bytes} bytes, mtime ${env.profundum?.mtime}, SHA-256 ${env.profundum?.sha256}, version ${env.profundum?.version}, the bundle lane P5 built for this HEAD); CPU: ${env.cpu}, ${env.logicalCpus} logical CPUs, nothing else running (\`busyMachine()\` empty); Windows: ${env.windows}; tools: ${env.generator ?? 'generator unknown'}, ${env.cmake}, node ${env.node}, ${env.pwsh}`,
    `- **Records:** ${recordFiles.map(recordFileLine).join(', ')}; run ${lane.startedAt.slice(0, 10)}, last line \`${lane.pass ? `LANE-T5 PASS: ${FIXTURE_CASE}, ${PROFUNDUM_CASE}` : `LANE-T5 FAIL at ${lane.failedStep}: ${lane.reason}`}\``,
    '- **Result:**',
    `  - Checks: ${lane.checks.map((c) => `${c.name} \`${c.verdict ?? 'no verdict'}\` (exit ${c.exit})`).join(', ')}; builds: ${lane.builds.length ? lane.builds.map((b) => `exit ${b.exit}`).join(', ') : 'none'}.`,
    ...caseResultLines(FIXTURE_CASE),
    ...caseResultLines(PROFUNDUM_CASE),
    `  - Cases run: ${lane.casesRun.length ? lane.casesRun.map((n) => `\`${n}\``).join(', ') : 'none'}; fixture ${fx.pass ? 'pass' : 'fail'}, Profundum ${pf.pass ? 'pass' : 'fail'}.`,
    `- **Answer:** ${answer}`,
    '',
  ].join(nl);

  let text = fs.readFileSync(RESULTS_MD, 'utf8');
  const crlf = text.includes('\r\n');
  if (crlf) text = text.replace(/\r\n/g, '\n');
  const start = text.search(/^### P5-01\b/m);
  if (start >= 0) {
    const rest = text.slice(start + 1);
    const nextRel = rest.search(/^#{2,3} /m);
    const end = nextRel >= 0 ? start + 1 + nextRel : text.length;
    text = `${text.slice(0, start)}${entry}${end < text.length ? '\n' : ''}${text.slice(end)}`;
  } else {
    text = `${text.replace(/\n*$/, '\n')}\n${entry}`;
  }
  fs.writeFileSync(RESULTS_MD, crlf ? text.replace(/\n/g, '\r\n') : text);
  say(`results.md: P5-01 ${start >= 0 ? 'replaced' : 'written'}`);
}

// ---- 1. preconditions (nothing launched) ---------------------------------------------------------------------------
let busy;
try {
  busy = busyMachine();
} catch (err) {
  refuse(err.message);
}
if (busy) refuse(`the machine is busy (${busy})`);
try {
  lane.environment.cmake = requireTool('cmake', [CMAKE, '--version'], 'cmake version').split(/\r?\n/)[0].trim();
  lane.environment.pwsh = requireTool('pwsh', ['pwsh', '--version'], 'PowerShell ').split(/\r?\n/)[0].trim();
} catch (err) {
  refuse(err.message);
}
const cacheFile = path.join(REPO_ROOT, TREE, 'CMakeCache.txt');
if (!fs.existsSync(cacheFile)) refuse(`${TREE}/CMakeCache.txt missing (the phase tree is not configured)`);
try {
  checkInstallsOff(cacheFile);
} catch (err) {
  refuse(`${TREE} is not installs-OFF (${err.message})`);
}
const generator = /^CMAKE_GENERATOR:INTERNAL=(.*)$/m.exec(fs.readFileSync(cacheFile, 'utf8'));
lane.environment.generator = generator ? generator[1].trim() : null;
try {
  lane.environment.head = headCommit();
  lane.environment.phaseBase = phaseBase();
} catch (err) {
  refuse(err.message);
}
if (!lane.environment.phaseBase) refuse('records/start.md has no "Phase base:" line');
const profBinaryAbs = path.join(REPO_ROOT, PROFUNDUM_BINARY);
if (!fs.existsSync(P5_RECORD) || !fs.existsSync(profBinaryAbs)) refuse('run lane P5 first (its record or the Profundum bundle is missing)');
const p5Text = fs.readFileSync(P5_RECORD, 'utf8');
const profSha = sha256File(profBinaryAbs);
if (!p5Text.includes(lane.environment.head)) refuse(`run lane P5 first (records/lane-p5/result.json does not name HEAD ${lane.environment.head})`);
if (!p5Text.includes(profSha)) refuse(`run lane P5 first (records/lane-p5/result.json does not hold the Profundum binary's SHA-256 ${profSha})`);
const profStat = fs.statSync(profBinaryAbs);
let profVersion = null;
try {
  profVersion = JSON.parse(fs.readFileSync(path.join(REPO_ROOT, 'plugins', 'profundum', 'version.json'), 'utf8')).version;
} catch {
  profVersion = null;
}
lane.environment.profundum = { bundle: PROFUNDUM_BUNDLE, binary: PROFUNDUM_BINARY, bytes: profStat.size,
  mtime: profStat.mtime.toISOString(), sha256: profSha, version: profVersion, laneP5Record: rel(P5_RECORD) };

fs.mkdirSync(RECORD_DIR, { recursive: true });
for (const f of fs.readdirSync(RECORD_DIR)) {
  if (f === 'result.json' || /^lane-t5-.*\.log$/.test(f)) fs.rmSync(path.join(RECORD_DIR, f));
}
const cpu = spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-Command', '(Get-CimInstance Win32_Processor).Name'],
  { encoding: 'utf8', windowsHide: true, timeout: 60000 });
lane.environment.cpu = cpu.status === 0 ? cpu.stdout.trim() : null;
const win = spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-Command', '[System.Environment]::OSVersion.VersionString'],
  { encoding: 'utf8', windowsHide: true, timeout: 60000 });
lane.environment.windows = win.status === 0 ? win.stdout.trim() : null;
lane.environment.node = process.version;
lane.environment.logicalCpus = os.cpus().length;

// ---- 2. a fresh executable in the phase tree -----------------------------------------------------------------------
let checked = await check('check-1');
if (checked.rc === 2 || checked.verdict === null) {
  finish(1, 'check', `run-cpu-tests.js --check exited ${checked.rc} without a ${SUITE} verdict; see ${checked.log}`);
}
let built = false;
if (checked.verdict !== 'READY') {
  // STALE / NOT BUILT (spec "Lane T5" step 1), or SKIP: the stale check did not run (see the header).
  await build();
  built = true;
  checked = await check('check-2');
  if (checked.verdict === 'STALE' || checked.verdict === 'NOT BUILT' || checked.verdict === null || checked.rc !== 0) {
    finish(1, 'check', `after the build, run-cpu-tests.js --check still reports ${checked.verdict ?? 'no verdict'} (exit ${checked.rc}); see ${checked.log}`);
  }
}
const exeAbs = path.join(REPO_ROOT, EXE);
if (!fs.existsSync(exeAbs)) finish(1, 'check', `${EXE} missing`);
const exeStat = fs.statSync(exeAbs);
lane.environment.exe = { path: EXE, mtime: exeStat.mtime.toISOString(), bytes: exeStat.size, sha256: sha256File(exeAbs) };
// No selection file after READY = a build-wide reach: the runner then runs its whole filter, hidden case included.
const runnerSelectsProfundum = !Array.isArray(checked.selection) || checked.selection.includes(PROFUNDUM_CASE);
lane.runnerSelectsProfundum = runnerSelectsProfundum;
if (runnerSelectsProfundum) say(`the runner's selection names ${PROFUNDUM_CASE} or is unknown: the fixture case is timed through the PD14 route`);

// ---- 3. the fixture case, alone ------------------------------------------------------------------------------------
if (built) {
  const stillBusy = waitForIdle('after the build');
  if (stillBusy) finish(1, 'idle', `the machine did not idle after the build (${stillBusy})`);
}
timingReached = true;
const fixtureFailure = await runCase(FIXTURE_CASE, (n) => fixtureAttempt(n, runnerSelectsProfundum));

// ---- 4. a settle, then the Profundum case --------------------------------------------------------------------------
say(`settle ${SETTLE_MS / 1000} s`);
sleep(SETTLE_MS);
lane.settles.push({ before: PROFUNDUM_CASE, ms: SETTLE_MS });
const profundumFailure = await runCase(PROFUNDUM_CASE, profundumAttempt);

// ---- 5. verdict ----------------------------------------------------------------------------------------------------
const failures = [fixtureFailure, profundumFailure].filter(Boolean);
if (failures.length > 0) finish(1, 'timing', failures.join(' | '));
finish(0);
