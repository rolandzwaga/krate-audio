// lane-t-timing.mjs -- lane T, SC-008: KrateDemoFixture_PresentationDoesNotDelayProcess timed alone from the ON tree
// (specs/krate-demo-phase3 tasks.md T131; spec SC-008 steps 1 to 4; plan §3.13 `lane-t-timing.mjs`, PD14, risks R3, R4;
// FR-055, FR-083, FR-112). Record P3-06. Run by the main loop only, alone, on an idle machine; never by an agent.
// Reads no stdin, asks nothing, opens no socket, installs nothing (build/krate-demo-probes has every install switch OFF,
// checked before anything is launched).
//
// CLI: node specs/krate-demo-phase3/evidence/lane-t-timing.mjs
//
// Steps, in order:
//   1. Preconditions, before anything is launched (FR-107): busyMachine() (lane-common.mjs) is empty; the tools answer
//      (requireTool: C:/Program Files/CMake/bin/cmake.exe, pwsh); build/krate-demo-probes/CMakeCache.txt holds
//      KRATE_PRESENTATION_API:BOOL=ON, VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF and VSTWORK_INSTALL_PRESETS:BOOL=OFF (FR-112:
//      the ON tree, installs OFF).
//   2. node tools/run-cpu-tests.js --check --no-long --bin build/krate-demo-probes/bin/Release --base a7bcea25
//      krate_demo_fixture_tests. On STALE or NOT BUILT: build krate_demo_fixture_tests in build/krate-demo-probes,
//      capped (-- -m:2 /nr:false), then --check again; a second STALE / NOT BUILT ends the lane non-zero. Nothing is
//      ever built in build/windows-x64-release.
//   3. node tools/run-cpu-tests.js --no-long --bin build/krate-demo-probes/bin/Release --base a7bcea25
//      krate_demo_fixture_tests, alone. If its output says "SKIP krate_demo_fixture_tests (no timing case affected", the
//      ruled fallback (2026-12-15, PD14): pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe
//      build/krate-demo-probes/bin/Release/krate_demo_fixture_tests.exe -InputFile <file holding the case name>.
//   4. The case ran only when the output holds its `P3-06-RESULT {json}` line naming it (R3: a case that did not run is
//      a fail, never a pass). The line is parsed into specs/krate-demo/probes/records/P3-06/result.json (the case's JSON
//      as printed, FR-055's numbers). Pass: the route exited 0 and the record shows measured.p999Ns <= barNs,
//      operations.completed == 1000, operations.rejected == 0 and pass == true (spec SC-008 "Pass").
//   On a fail the lane waits until busyMachine() has been empty for 60 s and re-runs step 3 once before the result is
//   reported as a defect (root CLAUDE.md, timing tests).
//
// Additions to the task's command lines, with reasons:
//   - When --check prints "SKIP krate_demo_fixture_tests" (the timing reach selects no case), run-cpu-tests.js skips
//     the suite before its stale check (run-cpu-tests.js:178-198), so freshness is unproven and the fallback would time
//     whatever executable is there. Spec SC-008 step 2 requires a fresh executable, so the lane then runs the same capped
//     build (MSBuild's incremental build is the freshness check) and --check again.
//   - The build runs with _CL_=/MP6 beside -m:2: the SDK adds an unbounded /MP, and two projects at 32 compilers each ran
//     out of compiler heap on this machine (tasks.md T121 ruling 2).
//   - After a build the lane waits for the same 60 s of idle before timing, so the case never measures the cooldown of
//     the build (root CLAUDE.md: timing runs not concurrently and not back-to-back).
//   - Each idle wait gives up after 30 min (the lane ends non-zero, naming the last busy process) rather than wait
//     unattended forever.
//
// Writes (records/P3-06/, from this run only; earlier files of these names are removed first):
//   result.json              the P3-06-RESULT JSON of the last attempt that printed one
//   lane-t.json              route, commands, exit codes, checks, attempts (each with its parsed record), environment
//   lane-t-<step>.log        the full output of every command the lane ran
//
// Exit codes: 0 the case ran and passed; 1 a requirement failed (the last line names it); 2 refused: a busy machine, a
// missing tool or a tree that is not ON with installs OFF (nothing launched).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { busyMachine, REPO_ROOT, requireTool, writeJson } from './lane-common.mjs';

const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const TREE = 'build/krate-demo-probes';
const BIN = `${TREE}/bin/Release`;
const SUITE = 'krate_demo_fixture_tests';
const EXE = `${BIN}/${SUITE}.exe`;
const CASE = 'KrateDemoFixture_PresentationDoesNotDelayProcess';
const BASE = 'a7bcea25';
const OPERATIONS = 1000;   // fixture_timing_test.cpp:64 kOperations
const RESULT_PREFIX = 'P3-06-RESULT ';
const SKIP_MARK = `SKIP ${SUITE} (no timing case affected`;
const RUN_CPU_LOG = `f:/tmp/cpu_${SUITE}.log`;   // run-cpu-tests.js:215 writes the suite's full output here
const IDLE_MS = 60000;
const IDLE_POLL_MS = 15000;
const IDLE_GIVE_UP_MS = 30 * 60000;

const RECORD_DIR = path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'records', 'P3-06');
const RESULT_FILE = path.join(RECORD_DIR, 'result.json');
const LANE_FILE = path.join(RECORD_DIR, 'lane-t.json');

const REQUIRED_CACHE_LINES = ['KRATE_PRESENTATION_API:BOOL=ON', 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF',
  'VSTWORK_INSTALL_PRESETS:BOOL=OFF'];
const CHECK_ARGS = ['tools/run-cpu-tests.js', '--check', '--no-long', '--bin', BIN, '--base', BASE, SUITE];
const RUN_ARGS = ['tools/run-cpu-tests.js', '--no-long', '--bin', BIN, '--base', BASE, SUITE];
const BUILD_ARGS = ['--build', TREE, '--config', 'Release', '--target', SUITE, '--', '-m:2', '/nr:false'];

const lane = {
  script: 'specs/krate-demo-phase3/evidence/lane-t-timing.mjs',
  task: 'T131',
  probe: 'P3-06',
  covers: ['FR-055', 'FR-083', 'FR-112', 'SC-008'],
  case: CASE,
  tree: TREE,
  startedAt: new Date().toISOString(),
  pass: false,
  failedStep: null,
  reason: null,
  environment: {},
  checks: [],
  builds: [],
  idleWaits: [],
  attempts: [],
};
const t0 = Date.now();
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const say = (line) => console.log(line);

function finish(code, failedStep = null, reason = null) {
  lane.pass = code === 0;
  lane.failedStep = failedStep;
  lane.reason = reason;
  lane.wallClockS = (Date.now() - t0) / 1000;
  lane.finishedAt = new Date().toISOString();
  writeJson(LANE_FILE, lane);
  say(code === 0
    ? `LANE-T PASS: ${CASE} | records ${rel(RECORD_DIR)}`
    : `LANE-T FAIL at ${failedStep}: ${reason} | records ${rel(RECORD_DIR)}`);
  process.exit(code);
}

function refuse(reason) {
  say(`LANE-T REFUSED: ${reason}; nothing launched`);
  process.exit(2);
}

function sleep(ms) {
  Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, ms);
}

// Runs one command (no shell, cwd = repo root) with its output written to records/P3-06/lane-t-<name>.log as it
// arrives; resolves with the exit code, the whole output and the wall clock.
function runToLog(name, cmd, args, env = process.env) {
  const log = path.join(RECORD_DIR, `lane-t-${name}.log`);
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

async function check(name) {
  const r = await runToLog(name, process.execPath, CHECK_ARGS);
  const verdict = checkVerdict(r.output);
  lane.checks.push({ name, command: ['node', ...CHECK_ARGS], exit: r.rc, verdict, log: r.log, wallS: r.wallS });
  say(`${name}: ${verdict ?? 'no verdict line'} (exit ${r.rc})`);
  return { ...r, verdict };
}

async function build() {
  const r = await runToLog('build', CMAKE, BUILD_ARGS, { ...process.env, _CL_: '/MP6' });
  lane.builds.push({ command: [CMAKE, ...BUILD_ARGS], env: { _CL_: '/MP6' }, exit: r.rc, log: r.log, wallS: r.wallS });
  say(`build: exit ${r.rc} (${r.wallS.toFixed(0)} s)`);
  if (r.rc !== 0) finish(1, 'build', `cmake --build exited ${r.rc}; see ${r.log}`);
}

// Every P3-06-RESULT line of the output whose JSON names the case, parsed (the last one wins).
function parseResult(output) {
  let record = null;
  for (const raw of output.split(/\r?\n/)) {
    const at = raw.indexOf(RESULT_PREFIX);
    if (at < 0) continue;
    try {
      const parsed = JSON.parse(raw.slice(at + RESULT_PREFIX.length).trim());
      if (parsed && parsed.case === CASE) record = parsed;
    } catch {
      // A truncated line is not a record; the case then counts as not run.
    }
  }
  return record;
}

// SC-008's pass rule read from the record, field by field, beside the case's own `pass`.
function recordVerdict(rec) {
  const p999 = rec?.measured?.p999Ns;
  const bar = rec?.barNs;
  const completed = rec?.operations?.completed;
  const rejected = rec?.operations?.rejected;
  const failures = [];
  if (typeof p999 !== 'number' || typeof bar !== 'number' || !(p999 <= bar)) failures.push(`measured p99.9 ${p999} ns > bar ${bar} ns`);
  if (completed !== OPERATIONS) failures.push(`completed ${completed} != ${OPERATIONS}`);
  if (rejected !== 0) failures.push(`rejected ${rejected} != 0`);
  if (rec?.pass !== true) failures.push(`the case's pass = ${rec?.pass}`);
  return failures;
}

// Step 3 and 4, one attempt: run-cpu-tests.js, or the ruled fallback when the timing reach selects no case.
async function attempt(n) {
  const entry = { attempt: n, startedAt: new Date().toISOString() };
  fs.rmSync(RUN_CPU_LOG, { force: true });   // no earlier run's suite log reaches this attempt
  const r = await runToLog(`attempt-${n}-run-cpu-tests`, process.execPath, RUN_ARGS);
  entry.runCpuTests = { command: ['node', ...RUN_ARGS], exit: r.rc, log: r.log, wallS: r.wallS };
  let output = r.output;
  let exit = r.rc;
  if (r.output.includes(SKIP_MARK)) {
    entry.route = 'pin-perf-cores fallback (the timing reach selected no case)';
    const caseDir = fs.mkdtempSync(path.join(os.tmpdir(), 'lane-t-'));
    const caseFile = path.join(caseDir, 'cases.txt');
    fs.writeFileSync(caseFile, `"${CASE}"\n`);   // run-cpu-tests.js:147 specLine form
    const args = ['-NoProfile', '-File', 'tools/pin-perf-cores.ps1', '-Exe', EXE, '-InputFile', caseFile];
    const f = await runToLog(`attempt-${n}-pin-perf-cores`, 'pwsh', args);
    fs.rmSync(caseDir, { recursive: true, force: true });
    entry.fallback = { command: ['pwsh', ...args], caseFileContent: `"${CASE}"`, exit: f.rc, log: f.log, wallS: f.wallS };
    output = f.output;
    exit = f.rc;
  } else {
    entry.route = 'run-cpu-tests.js';
    if (fs.existsSync(RUN_CPU_LOG)) {
      const suiteLog = path.join(RECORD_DIR, `lane-t-attempt-${n}-suite.log`);
      fs.copyFileSync(RUN_CPU_LOG, suiteLog);
      entry.runCpuTests.suiteLog = rel(suiteLog);
      output += `\n${fs.readFileSync(RUN_CPU_LOG, 'utf8')}`;
    } else {
      entry.runCpuTests.suiteLog = null;   // the suite never ran (STALE, NOT BUILT or a usage error)
    }
  }
  entry.exit = exit;
  const pin = /^pin-perf-cores: .*$/m.exec(output);
  entry.pinLine = pin ? pin[0].trim() : null;
  entry.record = parseResult(output);
  entry.caseRan = entry.record !== null;
  entry.failures = entry.caseRan ? recordVerdict(entry.record) : [`${CASE} did not run: no P3-06-RESULT line names it (R3)`];
  if (entry.caseRan && exit !== 0) entry.failures.push(`the run exited ${exit}`);
  entry.pass = entry.failures.length === 0;
  entry.finishedAt = new Date().toISOString();
  lane.attempts.push(entry);
  if (entry.record) writeJson(RESULT_FILE, entry.record);
  say(`attempt ${n} (${entry.route}): ${entry.pass ? 'PASS' : `FAIL: ${entry.failures.join('; ')}`}`);
  return entry;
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
if (!fs.existsSync(cacheFile)) refuse(`${TREE}/CMakeCache.txt missing (the ON tree is not configured)`);
const cacheLines = fs.readFileSync(cacheFile, 'utf8').split(/\r?\n/).map((l) => l.trim());
const missingCache = REQUIRED_CACHE_LINES.filter((want) => !cacheLines.includes(want));
if (missingCache.length > 0) refuse(`${TREE}/CMakeCache.txt lacks ${missingCache.join(', ')} (FR-112: ON, installs OFF)`);

fs.mkdirSync(RECORD_DIR, { recursive: true });
for (const f of fs.readdirSync(RECORD_DIR)) {
  if (f === 'result.json' || f === 'lane-t.json' || /^lane-t-.*\.log$/.test(f)) fs.rmSync(path.join(RECORD_DIR, f));
}
const head = spawnSync('git', ['rev-parse', 'HEAD'], { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
lane.environment.head = head.status === 0 ? head.stdout.trim() : null;
const cpu = spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-Command', '(Get-CimInstance Win32_Processor).Name'],
  { encoding: 'utf8', windowsHide: true, timeout: 60000 });
lane.environment.cpu = cpu.status === 0 ? cpu.stdout.trim() : null;
lane.environment.node = process.version;
lane.environment.logicalCpus = os.cpus().length;

// ---- 2. a fresh executable in the ON tree --------------------------------------------------------------------------
let checked = await check('check-1');
if (checked.rc === 2 || checked.verdict === null) {
  finish(1, 'check', `run-cpu-tests.js --check exited ${checked.rc} without a ${SUITE} verdict; see ${checked.log}`);
}
let built = false;
if (checked.verdict !== 'READY') {
  // STALE / NOT BUILT (plan §3.13 step 2), or SKIP: the stale check did not run (see the header).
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
lane.environment.exe = { path: EXE, mtime: exeStat.mtime.toISOString(), bytes: exeStat.size };

// ---- 3 and 4. time the case alone, re-run once after an idle wait on a fail ----------------------------------------
if (built) {
  const stillBusy = waitForIdle('after the build');
  if (stillBusy) finish(1, 'idle', `the machine did not idle after the build (${stillBusy})`);
}
let result = await attempt(1);
if (!result.pass) {
  const stillBusy = waitForIdle('before the re-run');
  if (stillBusy) finish(1, 'idle', `attempt 1 failed (${result.failures.join('; ')}) and the machine did not idle for the re-run (${stillBusy})`);
  result = await attempt(2);
}
if (!result.pass) finish(1, 'timing', `attempt ${result.attempt}: ${result.failures.join('; ')}`);
finish(0);
