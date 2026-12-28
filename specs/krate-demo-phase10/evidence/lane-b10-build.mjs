// lane-b10-build.mjs -- lane B10: the phase build that lane C10 checks against (specs/krate-demo-phase10 tasks.md
// T024; spec "Lanes" row B10; plan §10.1, binding). Phase 9's lane B9 script
// (specs/krate-demo-phase9/evidence/lane-b9-build.mjs) with this phase's records. Run by the main loop, nothing else
// running; never by an agent. Reads no stdin, asks nothing, opens no socket, installs nothing (the phase tree's two
// install switches are checked OFF before anything is launched; nothing is ever built in build/windows-x64-release).
//
// CLI: node specs/krate-demo-phase10/evidence/lane-b10-build.mjs        (no arguments)
//
// Steps, in order:
//   preconditions, before anything is launched or written: busyMachine() null; CMake answers; the phase tree's
//     CMakeCache.txt holds VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF and VSTWORK_INSTALL_PRESETS:BOOL=OFF (checkInstallsOff);
//     tools/check-build-warnings.js present; HEAD and the phase base (records/start.md) readable;
//   1. one capped build "C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release
//      --target Profundum krate_demo_host krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false to
//      records/lane-b10/build.log;
//   2. node tools/check-build-warnings.js <log> (exit 0 required);
//   3. the four binaries found in the phase tree after the build (bin/ and VST3/, Release only; exactly one file of each
//      name), each recorded with its path, size, mtime and SHA-256; a missing or ambiguous one is named.
// Records under specs/krate-demo-phase10/evidence/records/lane-b10/ (replaced by each run that passes the
// preconditions): build.log, result.json (HEAD, phase base, the four binaries, pass / fail per check). Lane C10 reads
// result.json through lane-common.mjs's requireLaneB10ForHead().
//
// Exit codes: 0 every check passed; 1 a check failed (the last line names which); 2 usage, a busy machine, a missing
// tool or a missing input (nothing launched, nothing written).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  busyMachine, checkInstallsOff, headCommit, PHASE_TREE, phaseBase, RECORDS_DIR, REPO_ROOT, requireTool, sha256File,
  writeJson,
} from './lane-common.mjs';

const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const BUILD_ARGS = ['--build', PHASE_TREE, '--config', 'Release', '--target', 'Profundum', 'krate_demo_host',
  'krate_demo_host_tests', 'KrateDemoFixture', '--', '-m:2', '/nr:false'];
const CHECK_WARNINGS = 'tools/check-build-warnings.js';
const OUT = `${RECORDS_DIR}/lane-b10`;
const BUILD_GUARD_MS = 180 * 60_000; // a hang guard, not a timing bar

// The binaries of the record (lane-common.mjs LANE_B10_BINARIES), by file name. A bundle's binary has the bundle's name
// (e.g. VST3/Release/Profundum.vst3/Contents/x86_64-win/Profundum.vst3); the bundle directory itself is not a file.
const BINARIES = [
  ['krateDemoHost', 'krate_demo_host.exe'],
  ['krateDemoHostTests', 'krate_demo_host_tests.exe'],
  ['fixture', 'KrateDemoFixture.vst3'],
  ['profundum', 'Profundum.vst3'],
];
const SEARCH_DIRS = [`${PHASE_TREE}/bin`, `${PHASE_TREE}/VST3`];

const USAGE = 'usage: node specs/krate-demo-phase10/evidence/lane-b10-build.mjs (no arguments)';

const abs = (p) => path.resolve(REPO_ROOT, p);
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const tailLines = (text, n) => text.split(/\r?\n/).filter((l) => l.trim() !== '').slice(-n);

// Every file under dir (recursive) named `name` whose path has a Release directory.
function filesNamed(dir, name) {
  const found = [];
  const walk = (d) => {
    let entries;
    try {
      entries = fs.readdirSync(d, { withFileTypes: true });
    } catch {
      return;
    }
    for (const e of entries) {
      const p = path.join(d, e.name);
      if (e.isDirectory()) walk(p);
      else if (e.isFile() && e.name === name && rel(p).split('/').includes('Release')) found.push(p);
    }
  };
  walk(abs(dir));
  return found;
}

// { path, present, size, mtime, sha256 } of the single file of that name in the phase tree; present false with the
// candidates (none, or several) otherwise.
function binaryFacts(name) {
  const candidates = SEARCH_DIRS.flatMap((d) => filesNamed(d, name));
  if (candidates.length !== 1) return { name, path: null, present: false, candidates: candidates.map(rel) };
  const f = candidates[0];
  const st = fs.statSync(f);
  return { name, path: rel(f), present: true, size: st.size, mtime: st.mtime.toISOString(), sha256: sha256File(f) };
}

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

function git(args) {
  const r = spawnSync('git', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  return r.status === 0 ? r.stdout.trim() : null;
}

async function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`lane-b10-build: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }

  // ---- preconditions: nothing is launched or written before these hold ----------------------------------------------
  let cmakeVersion;
  let installLines;
  let generator;
  let head;
  let base;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    cmakeVersion = requireTool('cmake', [CMAKE, '--version'], 'cmake version').split(/\r?\n/)[0];
    installLines = checkInstallsOff(`${PHASE_TREE}/CMakeCache.txt`);
    const g = /^CMAKE_GENERATOR:INTERNAL=(.*)$/m.exec(fs.readFileSync(abs(`${PHASE_TREE}/CMakeCache.txt`), 'utf8'));
    generator = g ? g[1].trim() : null;
    if (!fs.existsSync(abs(CHECK_WARNINGS))) throw new Error(`${CHECK_WARNINGS} missing`);
    head = headCommit();
    base = phaseBase();
  } catch (err) {
    console.log(`lane-b10-build: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });
  const status = git(['status', '--porcelain', '--untracked-files=no']);
  const record = {
    script: 'specs/krate-demo-phase10/evidence/lane-b10-build.mjs',
    command: 'node specs/krate-demo-phase10/evidence/lane-b10-build.mjs',
    task: 'T024 (lane B10; plan §10.1)',
    startedAt: new Date().toISOString(),
    head,
    phaseBase: base,
    environment: {
      trackedChanges: status === null ? null : status !== '',
      windowsBuild: os.release(),
      node: process.version,
      cmake: cmakeVersion,
      generator,
      installLines,
    },
    build: null,
    warnings: null,
    binaries: null,
    checks: [],
  };
  const check = (id, title, pass, detail) => {
    record.checks.push({ id, title, pass, detail });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}`);
  };

  // ---- 1. one capped build, installs OFF ----------------------------------------------------------------------------
  const buildLog = abs(`${OUT}/build.log`);
  console.log(`build: "${CMAKE}" ${BUILD_ARGS.join(' ')} (log ${rel(buildLog)})`);
  const build = await runLogged(CMAKE, BUILD_ARGS, { cwd: REPO_ROOT }, buildLog, BUILD_GUARD_MS);
  const buildText = fs.existsSync(buildLog) ? fs.readFileSync(buildLog, 'utf8') : '';
  record.build = { command: `"${CMAKE}" ${BUILD_ARGS.join(' ')}`, ...build, log: rel(buildLog), logTail: tailLines(buildText, 40) };
  check('build', `Profundum, krate_demo_host, krate_demo_host_tests and KrateDemoFixture built in ${PHASE_TREE} (exit 0)`,
    build.exitCode === 0 && !build.timedOut,
    { exitCode: build.exitCode, signal: build.signal, error: build.error, timedOut: build.timedOut, wallMs: build.wallMs });

  // ---- 2. zero warnings ---------------------------------------------------------------------------------------------
  const warn = spawnSync(process.execPath, [abs(CHECK_WARNINGS), buildLog], {
    cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20,
  });
  record.warnings = { command: `node ${CHECK_WARNINGS} ${rel(buildLog)}`, exitCode: warn.status,
    output: tailLines(`${warn.stdout ?? ''}${warn.stderr ?? ''}`, 40) };
  check('build.warnings', `${CHECK_WARNINGS} on the build log exits 0`, warn.status === 0,
    { exitCode: warn.status, output: record.warnings.output });

  // ---- 3. the four binaries, found in the phase tree ----------------------------------------------------------------
  record.binaries = {};
  for (const [key, name] of BINARIES) {
    const facts = binaryFacts(name);
    record.binaries[key] = facts;
    const why = facts.present ? facts.path
      : facts.candidates.length === 0 ? `${name} missing` : `${name} ambiguous: ${facts.candidates.join(', ')}`;
    check(`binary.${key}`, `${name} in ${PHASE_TREE} (${why})`, facts.present, facts);
  }

  // ---- record -------------------------------------------------------------------------------------------------------
  record.finishedAt = new Date().toISOString();
  const pass = record.checks.every((c) => c.pass);
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.id);
  record.pass = pass;
  record.lastLine = pass
    ? `lane-b10-build: PASS ${record.checks.length}/${record.checks.length} checks`
    : `lane-b10-build: FAIL ${failed.join(', ')} (${record.checks.length - failed.length}/${record.checks.length} checks passed)`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return pass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
