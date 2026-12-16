// lane-p-profundum.mjs -- lane P: unmodified Profundum does not support the Presentation API
// (specs/krate-demo-phase3 tasks.md T132; plan §3.13 "lane-p-profundum.mjs", binding; FR-017 Profundum row, FR-028,
// FR-059, FR-105, FR-107, SC-014). Run by the main loop, alone, never by an agent. Reads no stdin, asks nothing.
//
// CLI: node specs/krate-demo-phase3/evidence/lane-p-profundum.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched: busyMachine() (lane-common.mjs); CMake present
//     (`cmake --version`); build/krate-demo-probes configured with VSTWORK_COPY_TO_VST3_FOLDER=OFF,
//     VSTWORK_INSTALL_PRESETS=OFF (so the build installs nothing, FR-105) and KRATE_PRESENTATION_API=ON (the spike's
//     presentation methods); the spike and krate_demo_fixture_tests built (by the phase gate); the P1-01 step file and
//     P1-01's record present;
//   1. the SC-001 listing of the system locations before (system-listing.mjs --out);
//   2. "C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum
//      -- -m:2 /nr:false (the phase tree installs nothing; an up-to-date tree makes it a no-op);
//   3. krate_demo_fixture_tests.exe "KrateDemoFixture_ProfundumNotSupported" (one case by name), its P3-15-ROW line;
//   4. the spike headless on the build-tree Profundum.vst3: the P1-01 step file (load, param_info x5,
//      get_tail_samples, stop) with presentation_supported after load; presentation_supported = false, and the P1-01
//      process checks: the same setup calls in P1-01's order, each on thread `ui` with P1-01's tresult, every step
//      answered, a clean exit;
//   5. the listing after (taken whenever the listing before was, even after a failed step); system-listing.mjs
//      --compare (launch-env.mjs compareListings) must print `identical`.
// From that one run it writes specs/krate-demo/probes/records/P3-07/ (lane-p.json, listings-before.json,
// listings-after.json, spike-log.jsonl), records/P3-15/ (row.json, case-output.txt) and
// records/P3-01/profundum-row.json. Scratch (build log, spike work dir) goes under F:/tmp/krate-demo-phase3/lane-p/.
//
// Exit codes: 0 every check passed and the listings are identical; 1 a step or check failed (the last line names
// which); 2 usage, a busy machine, a missing tool or a missing input (nothing launched, nothing written).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { busyMachine, REPO_ROOT, requireTool, sha256File, writeJson } from './lane-common.mjs';
import { launchSpike, runSteps } from '../../../apps/krate-demo/probes/driver/probe-driver.mjs';
import { checkRemoved } from '../../../apps/krate-demo/probes/driver/launch-env.mjs';

const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const TREE = 'build/krate-demo-probes';
const BUILD_ARGS = ['--build', TREE, '--config', 'Release', '--target', 'Profundum', '--', '-m:2', '/nr:false'];
const BUNDLE = `${TREE}/VST3/Release/Profundum.vst3`; // explicit build-tree path, never a system folder (FR-059)
const BINARY = `${BUNDLE}/Contents/x86_64-win/Profundum.vst3`;
const SPIKE_EXE = `${TREE}/bin/Release/krate_demo_host_spike.exe`;
const FIXTURE_TESTS_EXE = `${TREE}/bin/Release/krate_demo_fixture_tests.exe`;
const CASE = 'KrateDemoFixture_ProfundumNotSupported';
const STEP_FILE = 'apps/krate-demo/probes/host-spike/steps/p1-01-load.json';
const P1_01_RESULT = 'specs/krate-demo/probes/records/P1-01/p1-01-load/result.json';
const SYSTEM_LISTING = 'specs/krate-demo-phase3/evidence/system-listing.mjs';
const RECORDS = 'specs/krate-demo/probes/records';
const WORK_ROOT = 'F:/tmp/krate-demo-phase3/lane-p';

// The cache entries that make the phase tree install nothing (FR-105) and compile the spike's presentation methods.
const REQUIRED_CACHE = {
  VSTWORK_COPY_TO_VST3_FOLDER: 'OFF',
  VSTWORK_INSTALL_PRESETS: 'OFF',
  KRATE_PRESENTATION_API: 'ON',
};

// kNoInterface on Windows, 0x80004002 (extern/vst3sdk/pluginterfaces/base/funknown.h:165), as the case prints it
// (fixture_bundle_test.cpp resultText: "0x%08X").
const K_NO_INTERFACE_TEXT = '0x80004002';

const BUILD_GUARD_MS = 180 * 60_000; // hang guards, not timing bars
const CASE_GUARD_MS = 120_000;
const CALL_GUARD_MS = 30_000;
const EXIT_WAIT_MS = 30_000;

const USAGE = 'usage: node specs/krate-demo-phase3/evidence/lane-p-profundum.mjs (no arguments)';

const abs = (rel) => path.resolve(REPO_ROOT, rel);
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const samePath = (a, b) => path.resolve(a).toLowerCase() === path.resolve(b).toLowerCase();
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const errInfo = (err) => ({ name: err?.name, message: err?.message, code: err?.code, data: err?.data });

function fileFacts(file) {
  if (!fs.existsSync(file)) return { path: rel(file), present: false };
  const st = fs.statSync(file);
  return { path: rel(file), present: true, size: st.size, mtime: st.mtime.toISOString(), sha256: sha256File(file) };
}

function tailLines(text, n) {
  return text.split(/\r?\n/).filter((l) => l.trim() !== '').slice(-n);
}

function readCache() {
  const file = abs(`${TREE}/CMakeCache.txt`);
  if (!fs.existsSync(file)) throw new Error(`${TREE}/CMakeCache.txt missing (the phase tree is not configured)`);
  const text = fs.readFileSync(file, 'utf8');
  const found = {};
  for (const [name, want] of Object.entries(REQUIRED_CACHE)) {
    const m = new RegExp(`^${name}:BOOL=(\\S+)\\s*$`, 'm').exec(text);
    found[name] = m ? m[1].toUpperCase() : null;
    if (found[name] !== want) throw new Error(`${TREE}/CMakeCache.txt: ${name} is ${found[name] ?? 'not set'}, lane P needs ${want}`);
  }
  return found;
}

function git(args) {
  const r = spawnSync('git', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  return r.status === 0 ? r.stdout.trim() : null;
}

function readLog(file) {
  if (!fs.existsSync(file)) return [];
  return fs.readFileSync(file, 'utf8').split(/\r?\n/).filter((l) => l.trim() !== '').map((l, index) => {
    try {
      return { index, ...JSON.parse(l) };
    } catch {
      return { index, event: '(unparsed)', text: l };
    }
  });
}

// node system-listing.mjs <args>; the listing is SC-001's, over launch-env.mjs protectedRoots.
function systemListing(args) {
  const r = spawnSync(process.execPath, [abs(SYSTEM_LISTING), ...args], {
    cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, timeout: 600_000, maxBuffer: 64 << 20,
  });
  return { args, exitCode: r.status, error: r.error ? r.error.message : null, stdout: r.stdout ?? '', stderr: r.stderr ?? '' };
}

// The build, its output streamed to a log file (it can be long); resolves { exitCode, signal, wallMs, timedOut }.
function runBuild(logFile) {
  return new Promise((resolve) => {
    const out = fs.createWriteStream(logFile);
    const t0 = Date.now();
    const child = spawn(CMAKE, BUILD_ARGS, { cwd: REPO_ROOT, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] });
    child.stdout.pipe(out, { end: false });
    child.stderr.pipe(out, { end: false });
    let timedOut = false;
    const guard = setTimeout(() => { timedOut = true; child.kill(); }, BUILD_GUARD_MS);
    const finish = (exitCode, signal, error) => {
      clearTimeout(guard);
      out.end(() => resolve({ exitCode, signal, error, wallMs: Date.now() - t0, timedOut }));
    };
    child.once('error', (err) => finish(null, null, err.message));
    child.once('close', (code, signal) => finish(code, signal, null));
  });
}

// Step 3: the hidden case by name, and its P3-15-ROW line.
function runFixtureCase(workDir) {
  const r = spawnSync(abs(FIXTURE_TESTS_EXE), [CASE], {
    cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, timeout: CASE_GUARD_MS, maxBuffer: 64 << 20,
  });
  const output = `${r.stdout ?? ''}${r.stderr ?? ''}`;
  const outputFile = path.join(workDir, 'fixture-case.txt');
  fs.writeFileSync(outputFile, output);
  const lines = output.split(/\r?\n/);
  const rowLines = lines.filter((l) => l.startsWith('P3-15-ROW '));
  let row = null;
  let rowError = null;
  if (rowLines.length === 1) {
    try {
      row = JSON.parse(rowLines[0].slice('P3-15-ROW '.length));
    } catch (err) {
      rowError = err.message;
    }
  }
  const bundleLine = lines.find((l) => l.startsWith('FIXTURE-BUNDLE ')) ?? null;
  // Risk R3: a case that did not run is a fail, never a pass; Catch2's summary must count exactly one test case.
  const summary = lines.find((l) => /^All tests passed \(\d+ assertions? in 1 test case\)/.test(l.trim())) ?? null;
  return {
    command: `${FIXTURE_TESTS_EXE} "${CASE}"`,
    exitCode: r.status,
    signal: r.signal,
    error: r.error ? r.error.message : null,
    outputFile,
    rowLines: rowLines.length,
    row,
    rowError,
    bundleLine,
    summary: summary ? summary.trim() : null,
  };
}

// Step 4: the spike on the P1-01 step file, with presentation_supported after load.
async function runSpike(workDir, stepsJson) {
  const steps = stepsJson.steps;
  const derived = {
    ...stepsJson,
    module: BUNDLE,
    comment: `lane P (T132): ${STEP_FILE} on the build-tree Profundum, presentation_supported after load`,
    steps: [steps[0], { call: 'presentation_supported' }, ...steps.slice(1)],
  };
  const events = [];
  const out = { derivedSteps: derived, events, error: null, kills: [], exit: null };
  let stray = 0;
  let spawned;
  try {
    spawned = await launchSpike({
      exe: abs(SPIKE_EXE),
      steps: derived,
      mode: 'headless',
      transport: 'stdio',
      recordDir: workDir,
      onStray: (bytes) => { stray += bytes.length; },
    });
  } catch (err) {
    out.error = { where: 'launch', ...errInfo(err) };
    out.kills = err.kills ?? [];
    return out;
  }
  const { client, child, launch, ready } = spawned;
  out.ready = ready;
  out.args = launch.args;
  const exited = new Promise((resolve) => {
    if (child.exitCode !== null || child.signalCode !== null) resolve({ code: child.exitCode, signal: child.signalCode });
    else child.once('exit', (code, signal) => resolve({ code, signal }));
  });
  try {
    await runSteps(derived, {
      client,
      log: (entry) => events.push({ t: Date.now(), ...entry }),
      modulePath: launch.modulePath,
      appData: launch.appData,
      timeoutMs: CALL_GUARD_MS,
    });
  } catch (err) {
    out.error = { where: 'steps', ...errInfo(err) };
    spawned.kill(`lane P: ${err.message}`);
  }
  out.exit = await Promise.race([exited, sleep(EXIT_WAIT_MS).then(() => null)]);
  if (out.exit === null) {
    spawned.kill(`no exit within ${EXIT_WAIT_MS} ms after the last step`);
    out.exit = await Promise.race([exited, sleep(EXIT_WAIT_MS).then(() => ({ code: null, signal: 'no exit event' }))]);
  }
  client.close();
  out.kills = spawned.kills;
  out.strayStdoutBytes = stray;
  out.probeRoot = launch.probeRoot;
  out.probeRootRemoved = checkRemoved(launch.probeRoot);
  out.logFile = launch.logPath;
  const stderrFile = path.join(workDir, 'spike-stderr.txt');
  out.stderr = fs.existsSync(stderrFile) ? fs.readFileSync(stderrFile, 'utf8') : null;
  return out;
}

// The spike's checks: presentation_supported = false, and P1-01's process checks.
function spikeChecks(spike, stepsJson, p1) {
  const results = (method) => spike.events.filter((e) => e.event === 'result' && e.method === method);
  const errors = spike.events.filter((e) => e.event === 'error');
  const log = spike.logFile ? readLog(spike.logFile) : [];
  const checks = [];
  const check = (id, title, pass, detail) => checks.push({ id, title, pass, detail });

  const moduleCreate = log.filter((l) => l.event === 'module_create');
  check('spike.module', 'module_create ok on the build-tree Profundum.vst3, by explicit path',
    moduleCreate.length === 1 && moduleCreate[0].ok === true && samePath(moduleCreate[0].path ?? '', abs(BUNDLE)),
    { moduleCreate, expected: BUNDLE });

  const load = results('load')[0]?.result ?? null;
  check('spike.load', `load answers class ${stepsJson.uid} named ${stepsJson.plugin}`,
    load !== null && load.classInfo?.cid === stepsJson.uid && load.classInfo?.name === stepsJson.plugin,
    { classInfo: load?.classInfo ?? null, controllerCid: load?.controllerCid ?? null, paramCount: load?.paramCount ?? null });

  const want = p1.analysis.setupCalls.map((c) => ({ call: c.call, tresult: c.tresult }));
  const got = (load?.setupCalls ?? []).map((c) => ({ call: c.call, tresult: c.tresult, thread: c.thread }));
  const setupPass = got.length === want.length && got.every((c, i) => c.call === want[i].call
    && c.tresult === want[i].tresult && c.thread === 'ui');
  check('spike.setup', "the setup calls of P1-01, in P1-01's order, each on thread ui with P1-01's tresult", setupPass,
    { p1_01: want, measured: got });

  const supported = results('presentation_supported')[0]?.result ?? null;
  const adapterLine = log.filter((l) => l.event === 'presentation_adapter_created');
  check('spike.presentation_supported', 'presentation_supported answers false (FR-028)',
    supported !== null && supported.supported === false && adapterLine.length === 1 && adapterLine[0].supported === false,
    { answer: supported, presentationAdapterCreated: adapterLine });

  const ids = stepsJson.steps.filter((s) => s.call === 'param_info').map((s) => s.params.id);
  const infos = results('param_info').map((e) => e.result);
  const p1Info = new Map(p1.analysis.paramInfo.map((i) => [i.id, i]));
  check('spike.param_info', `param_info answers for the ${ids.length} P1-01 ids`,
    infos.length === ids.length && infos.every((info, i) => info?.id === ids[i]),
    {
      ids,
      measured: infos,
      // Informative: whether each answer equals P1-01's (Profundum may have changed since 2026-12-13).
      sameAsP1_01: infos.map((info) => ({ id: info?.id ?? null, same: JSON.stringify(info) === JSON.stringify(p1Info.get(info?.id)) })),
    });

  const tail = results('get_tail_samples')[0]?.result ?? null;
  check('spike.tail', 'get_tail_samples answers a sample count', Number.isInteger(tail?.tailSamples) && tail.tailSamples >= 0,
    { measured: tail, p1_01: p1.analysis.tail });

  const stop = results('stop')[0]?.result ?? null;
  check('spike.stop', 'stop answered, exit 0, no kill, stray stdout 0, probe root removed',
    stop !== null && spike.exit?.code === 0 && spike.kills.length === 0 && spike.strayStdoutBytes === 0
      && spike.probeRootRemoved === true && errors.length === 0 && spike.error === null,
    { stopSteps: stop?.steps ?? null, stopErrors: stop?.errors ?? null, exit: spike.exit, kills: spike.kills,
      strayStdoutBytes: spike.strayStdoutBytes ?? null, probeRootRemoved: spike.probeRootRemoved ?? null, rpcErrors: errors,
      error: spike.error });
  return { checks, log, supported, adapterLine };
}

async function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`lane-p-profundum: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }

  // ---- preconditions (FR-107): nothing is launched before these hold --------------------------------------------
  let busy;
  let cmakeVersion;
  let cache;
  let stepsJson;
  let p1;
  try {
    busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    cmakeVersion = requireTool('cmake', [CMAKE, '--version'], 'cmake version').split(/\r?\n/)[0];
    cache = readCache();
    for (const file of [SPIKE_EXE, FIXTURE_TESTS_EXE]) {
      if (!fs.existsSync(abs(file))) throw new Error(`${file} missing (built by the phase gate)`);
    }
    for (const file of [STEP_FILE, P1_01_RESULT, SYSTEM_LISTING]) {
      if (!fs.existsSync(abs(file))) throw new Error(`${file} missing`);
    }
    stepsJson = JSON.parse(fs.readFileSync(abs(STEP_FILE), 'utf8'));
    const s = stepsJson.steps;
    if (!Array.isArray(s) || s[0]?.call !== 'load' || s[s.length - 1]?.call !== 'stop') {
      throw new Error(`${STEP_FILE}: expected load first and stop last`);
    }
    p1 = JSON.parse(fs.readFileSync(abs(P1_01_RESULT), 'utf8'));
    if (!Array.isArray(p1.analysis?.setupCalls) || !Array.isArray(p1.analysis?.paramInfo)) {
      throw new Error(`${P1_01_RESULT}: no analysis.setupCalls / analysis.paramInfo`);
    }
  } catch (err) {
    console.log(`lane-p-profundum: refused: ${err.message}`);
    return 2;
  }

  const workDir = path.join(WORK_ROOT, new Date().toISOString().replace(/[:.]/g, '-'));
  fs.mkdirSync(workDir, { recursive: true });
  const status = git(['status', '--porcelain', '--untracked-files=no']);
  const record = {
    script: 'specs/krate-demo-phase3/evidence/lane-p-profundum.mjs',
    command: 'node specs/krate-demo-phase3/evidence/lane-p-profundum.mjs',
    task: 'T132 (lane P, SC-014; FR-017 Profundum row, FR-028, FR-059, FR-105)',
    startedAt: new Date().toISOString(),
    workDir,
    environment: {
      commit: git(['rev-parse', 'HEAD']),
      trackedChanges: status === null ? null : status !== '',
      windowsBuild: os.release(),
      node: process.version,
      cmake: cmakeVersion,
      cache,
      spikeExe: fileFacts(abs(SPIKE_EXE)),
      fixtureTestsExe: fileFacts(abs(FIXTURE_TESTS_EXE)),
    },
    checks: [],
  };
  const check = (id, title, pass, detail) => {
    record.checks.push({ id, title, pass, detail });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}`);
  };

  // ---- 1. listing before --------------------------------------------------------------------------------------
  const before = path.join(workDir, 'listings-before.json');
  const after = path.join(workDir, 'listings-after.json');
  record.listingBefore = systemListing(['--out', before]);
  const haveBefore = record.listingBefore.exitCode === 0 && fs.existsSync(before);
  check('listing.before', 'SC-001 listing of the system locations taken before the build', haveBefore,
    { exitCode: record.listingBefore.exitCode, stdout: record.listingBefore.stdout, stderr: record.listingBefore.stderr });

  let caseRun = null;
  let spike = null;
  let spikeResult = null;
  if (haveBefore) {
    // ---- 2. build Profundum in the phase tree (installs nothing) ------------------------------------------------
    const binaryBefore = fileFacts(abs(BINARY));
    const buildLog = path.join(workDir, 'build.log');
    console.log(`build: "${CMAKE}" ${BUILD_ARGS.join(' ')} (log ${buildLog})`);
    const build = await runBuild(buildLog);
    const buildText = fs.existsSync(buildLog) ? fs.readFileSync(buildLog, 'utf8') : '';
    const binaryAfter = fileFacts(abs(BINARY));
    record.build = {
      command: `"${CMAKE}" ${BUILD_ARGS.join(' ')}`,
      ...build,
      log: { path: buildLog, ...(fs.existsSync(buildLog) ? { size: fs.statSync(buildLog).size, sha256: sha256File(buildLog) } : {}) },
      logTail: tailLines(buildText, 40),
      binaryBefore,
      binaryAfter,
      rebuilt: binaryBefore.sha256 !== binaryAfter.sha256 || binaryBefore.mtime !== binaryAfter.mtime,
    };
    record.environment.module = { bundle: BUNDLE, binary: binaryAfter };
    const built = build.exitCode === 0 && !build.timedOut && binaryAfter.present;
    check('build', `Profundum built in ${TREE} (exit 0, the bundle present)`, built,
      { exitCode: build.exitCode, timedOut: build.timedOut, wallMs: build.wallMs, binary: binaryAfter });

    if (built) {
      // ---- 3. the hidden case by name --------------------------------------------------------------------------
      caseRun = runFixtureCase(workDir);
      const row = caseRun.row;
      record.fixtureCase = caseRun;
      check('case', `${CASE}: exit 0, one test case run, one P3-15-ROW line`,
        caseRun.exitCode === 0 && caseRun.summary !== null && caseRun.rowLines === 1 && row !== null,
        { exitCode: caseRun.exitCode, summary: caseRun.summary, rowLines: caseRun.rowLines, rowError: caseRun.rowError,
          error: caseRun.error });
      check('case.row', `P3-15-ROW: queryInterface ${K_NO_INTERFACE_TEXT} (kNoInterface), adapter supported false, refcount back, build-tree bundle`,
        row !== null && row.entry === 'P3-15' && row.case === CASE && row.queryInterface === K_NO_INTERFACE_TEXT
          && row.adapterSupported === false && row.controllerRefCountAfterRelease === row.controllerRefCountBeforeQuery
          && samePath(row.bundle ?? '', abs(BUNDLE)),
        { row, bundleLine: caseRun.bundleLine });

      // ---- 4. the spike, headless ------------------------------------------------------------------------------
      const spikeDir = path.join(workDir, 'spike');
      spike = await runSpike(spikeDir, stepsJson);
      spikeResult = spikeChecks(spike, stepsJson, p1);
      for (const c of spikeResult.checks) check(c.id, c.title, c.pass, c.detail);
      record.spike = {
        exe: SPIKE_EXE,
        bundle: BUNDLE,
        stepFile: STEP_FILE,
        args: spike.args ? spike.args.map((a) => (samePath(a, abs(BUNDLE)) ? BUNDLE : a)) : null,
        ready: spike.ready ?? null,
        stderr: spike.stderr ?? null,
        events: spike.events,
      };
    }
  }

  // ---- 5. listing after and the comparison (always, once a listing before exists) -------------------------------
  if (haveBefore) {
    record.listingAfter = systemListing(['--out', after]);
    const haveAfter = record.listingAfter.exitCode === 0 && fs.existsSync(after);
    record.listingCompare = haveAfter ? systemListing(['--compare', before, after]) : null;
    const verdict = record.listingCompare?.exitCode === 0 && record.listingCompare.stdout.trim() === 'identical'
      ? 'identical' : 'changed or not taken';
    check('listing', 'the system locations are identical before and after the lane (compareListings = identical)',
      verdict === 'identical',
      { after: { exitCode: record.listingAfter.exitCode, stdout: record.listingAfter.stdout, stderr: record.listingAfter.stderr },
        compare: record.listingCompare });
  }

  // ---- records ----------------------------------------------------------------------------------------------------
  record.finishedAt = new Date().toISOString();
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.id);
  record.pass = failed.length === 0;
  record.lastLine = record.pass
    ? `lane-p-profundum: PASS ${record.checks.length}/${record.checks.length} checks (kNoInterface, not supported, still processing, listings identical)`
    : `lane-p-profundum: FAIL ${failed.join(', ')}`;

  const p307 = abs(`${RECORDS}/P3-07`);
  fs.mkdirSync(p307, { recursive: true });
  if (fs.existsSync(before)) fs.copyFileSync(before, path.join(p307, 'listings-before.json'));
  if (fs.existsSync(after)) fs.copyFileSync(after, path.join(p307, 'listings-after.json'));
  if (spike?.logFile && fs.existsSync(spike.logFile)) fs.copyFileSync(spike.logFile, path.join(p307, 'spike-log.jsonl'));

  if (caseRun) {
    const p315 = abs(`${RECORDS}/P3-15`);
    fs.mkdirSync(p315, { recursive: true });
    fs.copyFileSync(caseRun.outputFile, path.join(p315, 'case-output.txt'));
    if (caseRun.row) writeJson(path.join(p315, 'row.json'), caseRun.row);
    record.fixtureCase.outputFile = `${RECORDS}/P3-15/case-output.txt`;
  }

  if (caseRun?.row && spikeResult) {
    const row = caseRun.row;
    const spikeThread = spikeResult.adapterLine[0]?.thread ?? null;
    const rowPass = record.checks.filter((c) => c.id === 'case' || c.id === 'case.row' || c.id === 'spike.presentation_supported')
      .every((c) => c.pass);
    writeJson(abs(`${RECORDS}/P3-01/profundum-row.json`), {
      entry: 'P3-01',
      row: 'FR-017 Profundum: transport (a) on unmodified Profundum',
      candidate: 'a',
      pass: rowPass,
      measured: `queryInterface(IEditController, IPresentationTransport::iid)=${row.queryInterface}`
        + `${row.queryInterface === K_NO_INTERFACE_TEXT ? ' (kNoInterface)' : ''}; refcount before=${row.controllerRefCountBeforeQuery}`
        + ` after release=${row.controllerRefCountAfterRelease}; PresentationHostAdapter supported=${row.adapterSupported};`
        + ` spike presentation_supported=${spikeResult.supported?.supported ?? 'no answer'}`,
      arrivalThread: { fixtureCase: row.callThread ?? null, spike: spikeThread },
      bundle: BUNDLE,
      sources: [`${RECORDS}/P3-15/row.json`, `${RECORDS}/P3-07/lane-p.json`],
      run: { script: record.script, startedAt: record.startedAt, commit: record.environment.commit },
    });
  }

  writeJson(path.join(p307, 'lane-p.json'), record);
  console.log(`record ${RECORDS}/P3-07/lane-p.json`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
