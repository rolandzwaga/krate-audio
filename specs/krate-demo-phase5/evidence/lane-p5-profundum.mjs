// lane-p5-profundum.mjs -- lane P5: the Krate Demo host on the real Profundum (specs/krate-demo-phase5 tasks.md T019;
// plan §10 row P5, binding; plan §7.1 "Hidden and timing cases" and §7.4 row host-profundum.adapter.test.ts; spec
// "Lane P5"; SC-001, SC-003 to SC-006, SC-010 to SC-014 and SC-047 on Profundum, SC-027 for this lane). Run by the main
// loop, unattended, nothing else running; never by an agent. Reads no stdin, asks nothing, opens no socket.
//
// CLI: node specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched: busyMachine() null; CMake present; the phase tree's cache holds the two
//     install lines OFF (checkInstallsOff, so the build installs nothing); system-listing.mjs, the adapter test file and
//     apps/krate-demo/node_modules/vitest present (the lane installs nothing);
//   1. the SC-027 listing of the system locations before;
//   2. one capped build "C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release
//      --target Profundum krate_demo_host krate_demo_host_tests -- -m:2 /nr:false to a log, then
//      node tools/check-build-warnings.js <log> (exit 0 required);
//   3. each hidden [.][krate-demo-host-profundum] case of plan §7.1 except KrateDemoHostProfundum_RealtimePacingBound
//      (lane T5's), by name from bin/Release/krate_demo_host_tests.exe with
//      KRATE_DEMO_PROFUNDUM_VST3=<tree>/VST3/Release/Profundum.vst3 (each case holds plan §6 rule 1 itself), the exe's
//      TCP connections and UDP endpoints sampled while it runs (any non-loopback row fails the lane);
//   4. npm run test:host -- tests/host-real/host-profundum.adapter.test.ts from apps/krate-demo with
//      KRATE_DEMO_HOST_EXE and KRATE_DEMO_PROFUNDUM_VST3;
//   5. the listing after (taken whenever the listing before was, even after a failed step) and the comparison
//      (identical required).
// Records under specs/krate-demo-phase5/evidence/records/lane-p5/ (replaced by each run that passes the
// preconditions): cases/<case>.log, sockets.json, vitest-adapter.log, listing-before.json, listing-after.json,
// build.log, result.json (HEAD, phase base, SHA-256 of the Profundum.vst3 binary, krate_demo_host.exe and
// krate_demo_host_tests.exe, null-depth lines per case, pass / fail per SC and per check). Lane W5 reads result.json's
// `head` and `binaries.*.sha256`.
//
// Exit codes: 0 every check passed; 1 a step or check failed (the last line names which); 2 usage, a busy machine, a
// missing tool or a missing input (nothing launched, nothing written).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  busyMachine, checkInstallsOff, compareListings, headCommit, listing, PHASE_TREE, phaseBase, RECORDS_DIR, REPO_ROOT,
  requireTool, runCaseByName, sha256File, writeJson,
} from './lane-common.mjs';

const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const BUILD_ARGS = ['--build', PHASE_TREE, '--config', 'Release', '--target', 'Profundum', 'krate_demo_host',
  'krate_demo_host_tests', '--', '-m:2', '/nr:false'];
const BUNDLE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`; // explicit build-tree path, never a system folder
const PROFUNDUM_BINARY = `${BUNDLE}/Contents/x86_64-win/Profundum.vst3`;
const HOST_EXE = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const TESTS_EXE = `${PHASE_TREE}/bin/Release/krate_demo_host_tests.exe`;
const APP_DIR = 'apps/krate-demo';
const ADAPTER_TEST = 'tests/host-real/host-profundum.adapter.test.ts';
const VITEST_COMMAND = `npm run test:host -- ${ADAPTER_TEST}`;
const SYSTEM_LISTING = 'specs/krate-demo-phase3/evidence/system-listing.mjs';
const CHECK_WARNINGS = 'tools/check-build-warnings.js';
const OUT = `${RECORDS_DIR}/lane-p5`;
const SOCKET_PERIOD_MS = 100;

// Plan §7.1 hidden table, row "SC-001, 003, 004, 005, 010, 011, 012, 013, 014 on Profundum", and the SCs each proves.
const CASES = [
  ['KrateDemoHostProfundum_LoadsByExplicitPath', ['SC-001']],
  ['KrateDemoHostProfundum_DumpMatchesEnum', ['SC-003']],
  ['KrateDemoHostProfundum_SetsEveryAutomatableParameter', ['SC-004']],
  ['KrateDemoHostProfundum_Q15On1001', ['SC-005']],
  ['KrateDemoHostProfundum_RendersRepeatably', ['SC-010']],
  ['KrateDemoHostProfundum_PanicLeavesSilence', ['SC-011']],
  ['KrateDemoHostProfundum_PresetsAndForeignRefusal', ['SC-012']],
  ['KrateDemoHostProfundum_ResetRestoresDefaults', ['SC-013']],
  ['KrateDemoHostProfundum_ApplyRestoresState', ['SC-014']],
];
// Plan §7.4: host-profundum.adapter.test.ts proves SC-004, SC-006, SC-012 and SC-047 on Profundum.
const ADAPTER_SCS = ['SC-004', 'SC-006', 'SC-012', 'SC-047'];
const LANE_SCS = ['SC-001', 'SC-003', 'SC-004', 'SC-005', 'SC-006', 'SC-010', 'SC-011', 'SC-012', 'SC-013', 'SC-014',
  'SC-047', 'SC-027'];

const BUILD_GUARD_MS = 180 * 60_000; // hang guards, not timing bars
const CASE_GUARD_MS = 30 * 60_000;
const VITEST_GUARD_MS = 30 * 60_000;

const USAGE = 'usage: node specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs (no arguments)';

const abs = (p) => path.resolve(REPO_ROOT, p);
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');

function fileFacts(file) {
  const f = abs(file);
  if (!fs.existsSync(f)) return { path: rel(f), present: false };
  const st = fs.statSync(f);
  return { path: rel(f), present: true, size: st.size, mtime: st.mtime.toISOString(), sha256: sha256File(f) };
}

const tailLines = (text, n) => text.split(/\r?\n/).filter((l) => l.trim() !== '').slice(-n);

// Spawns a command with its output to logFile; resolves { exitCode, signal, error, wallMs, timedOut }.
function runLogged(file, args, options, logFile, guardMs) {
  return new Promise((resolve) => {
    const out = fs.createWriteStream(logFile);
    const t0 = Date.now();
    const child = spawn(file, args, { windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'], ...options });
    child.stdout.pipe(out, { end: false });
    child.stderr.pipe(out, { end: false });
    let timedOut = false;
    const guard = setTimeout(() => { timedOut = true; child.kill(); }, guardMs);
    const finish = (exitCode, signal, error) => {
      clearTimeout(guard);
      out.end(() => resolve({ exitCode, signal, error, wallMs: Date.now() - t0, timedOut }));
    };
    child.once('error', (err) => finish(null, null, err.message));
    child.once('close', (code, signal) => finish(code, signal, null));
  });
}

// Lines of a case log that report a null depth (plan §7.1: null_depth.h, worst channel, never a digest).
const nullDepthLines = (log) => log.split(/\r?\n/).map((l) => l.trim()).filter((l) => /null/i.test(l) && /dB/.test(l));

function git(args) {
  const r = spawnSync('git', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  return r.status === 0 ? r.stdout.trim() : null;
}

async function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`lane-p5-profundum: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }

  // ---- preconditions: nothing is launched before these hold ---------------------------------------------------------
  let cmakeVersion;
  let installLines;
  let head;
  let base;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    cmakeVersion = requireTool('cmake', [CMAKE, '--version'], 'cmake version').split(/\r?\n/)[0];
    installLines = checkInstallsOff(`${PHASE_TREE}/CMakeCache.txt`);
    for (const file of [SYSTEM_LISTING, CHECK_WARNINGS, `${APP_DIR}/${ADAPTER_TEST}`, `${APP_DIR}/node_modules/vitest/package.json`]) {
      if (!fs.existsSync(abs(file))) throw new Error(`${file} missing`);
    }
    head = headCommit();
    base = phaseBase();
  } catch (err) {
    console.log(`lane-p5-profundum: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(`${OUT}/cases`), { recursive: true });
  const status = git(['status', '--porcelain', '--untracked-files=no']);
  const record = {
    script: 'specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs',
    command: 'node specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs',
    task: 'T019 (lane P5; plan §10 row P5)',
    startedAt: new Date().toISOString(),
    head,
    phaseBase: base,
    environment: {
      trackedChanges: status === null ? null : status !== '',
      windowsBuild: os.release(),
      node: process.version,
      cmake: cmakeVersion,
      installLines,
    },
    binaries: null,
    checks: [],
    cases: [],
  };
  const check = (id, title, pass, detail, scs = []) => {
    record.checks.push({ id, title, pass, scs, detail });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}`);
  };

  // ---- 1. listing before --------------------------------------------------------------------------------------------
  const before = listing(`${OUT}/listing-before.json`);
  const haveBefore = before.code === 0 && fs.existsSync(before.file);
  check('listing.before', 'SC-027 listing of the system locations taken before the build', haveBefore,
    { code: before.code, error: before.error, stdout: before.stdout, stderr: before.stderr }, ['SC-027']);

  const sockets = [];
  if (haveBefore) {
    // ---- 2. one capped build, installs OFF ------------------------------------------------------------------------
    const buildLog = abs(`${OUT}/build.log`);
    console.log(`build: "${CMAKE}" ${BUILD_ARGS.join(' ')} (log ${rel(buildLog)})`);
    const build = await runLogged(CMAKE, BUILD_ARGS, { cwd: REPO_ROOT }, buildLog, BUILD_GUARD_MS);
    const buildText = fs.existsSync(buildLog) ? fs.readFileSync(buildLog, 'utf8') : '';
    record.binaries = {
      profundum: fileFacts(PROFUNDUM_BINARY),
      krateDemoHost: fileFacts(HOST_EXE),
      krateDemoHostTests: fileFacts(TESTS_EXE),
    };
    record.build = { command: `"${CMAKE}" ${BUILD_ARGS.join(' ')}`, ...build, log: rel(buildLog), logTail: tailLines(buildText, 40) };
    const built = build.exitCode === 0 && !build.timedOut && Object.values(record.binaries).every((b) => b.present);
    check('build', `Profundum, krate_demo_host and krate_demo_host_tests built in ${PHASE_TREE} (exit 0, all three present)`,
      built, { exitCode: build.exitCode, timedOut: build.timedOut, wallMs: build.wallMs, binaries: record.binaries });

    const warn = spawnSync(process.execPath, [abs(CHECK_WARNINGS), buildLog], {
      cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20,
    });
    check('build.warnings', `${CHECK_WARNINGS} on the build log exits 0`, warn.status === 0,
      { exitCode: warn.status, output: tailLines(`${warn.stdout ?? ''}${warn.stderr ?? ''}`, 40) });

    if (built) {
      const env = { KRATE_DEMO_PROFUNDUM_VST3: abs(BUNDLE) };

      // ---- 3. the hidden Profundum cases by name, sockets sampled ---------------------------------------------------
      for (const [caseName, scs] of CASES) {
        console.log(`case: ${TESTS_EXE} "${caseName}"`);
        const r = await runCaseByName(TESTS_EXE, caseName, env, `${OUT}/cases/${caseName}.log`,
          { socketPeriodMs: SOCKET_PERIOD_MS, timeoutMs: CASE_GUARD_MS });
        const s = r.sockets;
        sockets.push({ case: caseName, ...s });
        record.cases.push({
          case: caseName,
          scs,
          command: `${TESTS_EXE} "${caseName}"`,
          exitCode: r.code,
          signal: r.signal,
          timedOut: r.timedOut,
          wallMs: r.wallMs,
          log: rel(r.logFile),
          summary: tailLines(r.log, 3),
          nullDepths: nullDepthLines(r.log),
          sockets: {
            periodMs: s.periodMs,
            samples: s.samples.length,
            samplesWhileAlive: s.samplesWhileAlive,
            firstSampleAfterSpawnMs: s.firstSampleAfterSpawnMs,
            measuredIntervalMs: s.measuredIntervalMs,
            nonLoopbackRows: s.nonLoopbackRows,
            errors: s.errors,
          },
        });
        check(`case.${caseName}`, `${caseName}: exit 0, exactly one test case run and passed`, r.oneCasePassed,
          { exitCode: r.code, timedOut: r.timedOut, summary: tailLines(r.log, 3) }, scs);
        check(`sockets.${caseName}`, `${caseName}: 0 non-loopback TCP connections or UDP endpoints, sampler without errors`,
          s.nonLoopbackRows === 0 && s.errors.length === 0,
          { nonLoopback: s.nonLoopback, errors: s.errors, samplesWhileAlive: s.samplesWhileAlive, periodMs: s.periodMs,
            measuredIntervalMs: s.measuredIntervalMs }, scs);
      }

      // ---- 4. the adapter half through vitest -----------------------------------------------------------------------
      const vitestLog = abs(`${OUT}/vitest-adapter.log`);
      console.log(`vitest: ${VITEST_COMMAND} (cwd ${APP_DIR}, log ${rel(vitestLog)})`);
      const vitest = await runLogged(VITEST_COMMAND, [], {
        cwd: abs(APP_DIR),
        shell: true, // npm is npm.cmd on Windows; the command is a constant, no argument comes from outside
        env: { ...process.env, ...env, KRATE_DEMO_HOST_EXE: abs(HOST_EXE) },
      }, vitestLog, VITEST_GUARD_MS);
      // eslint-disable-next-line no-control-regex -- strips colour codes should vitest emit them into a pipe
      const vitestText = (fs.existsSync(vitestLog) ? fs.readFileSync(vitestLog, 'utf8') : '').replace(/\x1b\[[0-9;]*m/g, '');
      // Vitest's summary line: "Tests  N passed (N)"; a run that skipped or failed a case is a fail, never a pass.
      const testsLine = vitestText.split(/\r?\n/).map((l) => l.trim()).find((l) => /^Tests\s+/.test(l)) ?? null;
      const passed = testsLine ? Number((/(\d+) passed/.exec(testsLine) ?? [])[1] ?? 0) : 0;
      const vitestPass = vitest.exitCode === 0 && !vitest.timedOut && testsLine !== null && passed > 0
        && !/failed|skipped|todo/.test(testsLine);
      record.vitest = { command: VITEST_COMMAND, cwd: APP_DIR, ...vitest, log: rel(vitestLog), testsLine, logTail: tailLines(vitestText, 30) };
      check('vitest.adapter', `${ADAPTER_TEST}: exit 0, every case passed, none skipped`, vitestPass,
        { exitCode: vitest.exitCode, timedOut: vitest.timedOut, testsLine }, ADAPTER_SCS);
    }

    // ---- 5. listing after and the comparison (always, once a listing before exists) ----------------------------------
    const after = listing(`${OUT}/listing-after.json`);
    const haveAfter = after.code === 0 && fs.existsSync(after.file);
    const compare = haveAfter ? compareListings(before.file, after.file) : { identical: false, lines: ['listing after not taken'] };
    record.listingCompare = compare;
    check('listing', 'the system locations are identical before and after the lane (compareListings identical)',
      compare.identical, { after: { code: after.code, stdout: after.stdout, stderr: after.stderr }, compare: compare.lines },
      ['SC-027']);
  }

  // ---- records ----------------------------------------------------------------------------------------------------
  writeJson(`${OUT}/sockets.json`, { periodMs: SOCKET_PERIOD_MS, method: 'GetExtendedTcpTable / GetExtendedUdpTable owner-PID tables, IPv4 + IPv6 (spec B-16)', runs: sockets });
  record.finishedAt = new Date().toISOString();
  const lanePass = record.checks.every((c) => c.pass);
  // An SC passes only when every check that names it ran and passed, and every lane-wide check (build, warnings,
  // listings) passed too.
  const laneWide = record.checks.filter((c) => c.scs.length === 0).every((c) => c.pass);
  record.sc = Object.fromEntries(LANE_SCS.map((sc) => {
    const own = record.checks.filter((c) => c.scs.includes(sc));
    return [sc, own.length > 0 && laneWide && own.every((c) => c.pass) ? 'pass' : 'fail'];
  }));
  record.pass = lanePass;
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.id);
  record.lastLine = lanePass
    ? `lane-p5-profundum: PASS ${record.checks.length}/${record.checks.length} checks (${CASES.length} cases, adapter, no non-loopback socket, listings identical)`
    : `lane-p5-profundum: FAIL ${failed.join(', ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return lanePass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
