// lane-p6-profundum.mjs -- lane P6: the plugin metadata catalog on the real Profundum (specs/krate-demo-phase6 tasks.md
// T018; plan §10 row P6, binding; plan §7.3 row metadata-profundum.test.ts, PD1, PD17; spec "Lanes that need the user
// or the main loop", lane P6). Proves on Profundum SC-001 to SC-006, SC-008, SC-009, SC-012, SC-013, SC-017 and SC-024
// to SC-026. Run by the main loop, unattended, nothing else running; never by an agent. Reads no stdin, asks nothing,
// opens no socket.
//
// CLI: node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs        (no arguments)
//
// Preconditions (plan §10 row P6 "What first"); a failed one exits 2 naming the reason. The read-only ones are checked
// before anything is launched or written; only then is the phase tree configured when its cache is missing:
//   1. busyMachine() null;  2. cmake.exe answers;  5. tools/check-build-warnings.js, Phase 3's system-listing.mjs,
//   apps/krate-demo/tests/host-real/metadata-profundum.test.ts, apps/krate-demo/node_modules/vitest and
//   plugins/profundum/demo/metadata.json exist;  6. HEAD and the phase base (records/start.md) resolve;
//   3. if build/krate-demo-probes/CMakeCache.txt is missing, plan PD1's configure, verbatim, logged to configure.log;
//   4. checkInstallsOff on the cache (both install lines OFF, so the build installs nothing and the user unloads
//      nothing), else exit 2.
// Steps, in order (plan §10 row P6 "What it runs"):
//   1. the system-location listing before (Phase 3's system-listing.mjs through listing());
//   2. one capped build "C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release
//      --target Profundum krate_demo_host -- -m:2 /nr:false to build.log, then node tools/check-build-warnings.js;
//   3. from apps/krate-demo, npm run test:host -- tests/host-real/metadata-profundum.test.ts with KRATE_DEMO_HOST_EXE
//      and KRATE_DEMO_PROFUNDUM_VST3 set to the phase tree's files and KRATE_DEMO_METADATA_EVIDENCE_DIR set to a fresh
//      mkdtemp directory (PD17), whose files are copied into the record and the directory removed;
//   4. the independent DS4 recomputation over the build-tree Profundum.vst3 (written below with node:crypto and node:fs;
//      nothing is imported from apps/krate-demo/src), compared with the evidence plugin-build.json bundleSha256 and the
//      snapshot's build.bundleSha256 (SC-009);
//   5. the listing after (taken whenever the listing before was, even after a failed step) and compareListings.
// The evidence directory is read by these names (the metadata-profundum.test.ts side of the PD17 hand-off):
//   plugin-metadata.json (the snapshot), plugin-build.json, generation-report.txt (the first run's report),
//   regeneration.txt (the second run's change report, `no change`), drift-plant.txt (the drift plant's stderr).
// Records under specs/krate-demo-phase6/evidence/records/lane-p6/ (replaced by each run that passes the read-only
// preconditions): configure.log (only when the lane configured), build.log, vitest.log, the five evidence files,
// bundle-hash.json (the listing and the three hashes), listing-before.json, listing-after.json and result.json (HEAD,
// phase base, the SHA-256 of Profundum.vst3/Contents/x86_64-win/Profundum.vst3, krate_demo_host.exe and
// plugins/profundum/demo/metadata.json, pass / fail per check and per SC). Lane U6 reads result.json's `pass` and
// `sidecar.sha256`.
//
// Exit codes: 0 every check passed; 1 a step or check failed (the last line names which); 2 usage, a busy machine, a
// missing tool or input, a failed configure or an installing cache (nothing built).

import { spawn, spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  busyMachine, checkInstallsOff, compareListings, headCommit, listing, PHASE_TREE, phaseBase, RECORDS_DIR, REPO_ROOT,
  requireTool, sha256File, writeJson,
} from './lane-common.mjs';

const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
// Plan PD1 (specs/krate-demo-phase6/plan.md:78-81), verbatim.
const CONFIGURE_ARGS = ['-S', '.', '-B', PHASE_TREE, '-G', 'Visual Studio 17 2022', '-A', 'x64',
  '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON', '-DSMTG_CXX_STANDARD=20',
  '-DVSTWORK_BUILD_TESTS=ON', '-DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON', '-DKRATE_PRESENTATION_API=ON',
  '-DVSTWORK_COPY_TO_VST3_FOLDER=OFF', '-DVSTWORK_INSTALL_PRESETS=OFF'];
const BUILD_ARGS = ['--build', PHASE_TREE, '--config', 'Release', '--target', 'Profundum', 'krate_demo_host', '--',
  '-m:2', '/nr:false'];
const CACHE = `${PHASE_TREE}/CMakeCache.txt`;
const BUNDLE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`; // explicit build-tree path, never a system folder
const PROFUNDUM_BINARY = `${BUNDLE}/Contents/x86_64-win/Profundum.vst3`;
const HOST_EXE = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const SIDECAR = 'plugins/profundum/demo/metadata.json';
const APP_DIR = 'apps/krate-demo';
const TEST_FILE = 'tests/host-real/metadata-profundum.test.ts';
const VITEST_COMMAND = `npm run test:host -- ${TEST_FILE}`;
const SYSTEM_LISTING = 'specs/krate-demo-phase3/evidence/system-listing.mjs';
const CHECK_WARNINGS = 'tools/check-build-warnings.js';
const OUT = `${RECORDS_DIR}/lane-p6`;
const EVIDENCE_FILES = ['plugin-metadata.json', 'plugin-build.json', 'generation-report.txt', 'regeneration.txt',
  'drift-plant.txt'];

// Plan §7.3 row metadata-profundum.test.ts and tasks.md T018 "Proves".
const TEST_SCS = ['SC-001', 'SC-002', 'SC-003', 'SC-004', 'SC-005', 'SC-006', 'SC-008', 'SC-009', 'SC-012', 'SC-013',
  'SC-017', 'SC-024', 'SC-025', 'SC-026'];
const LANE_SCS = TEST_SCS;

const CONFIGURE_GUARD_MS = 30 * 60_000; // hang guards, not timing bars
const BUILD_GUARD_MS = 180 * 60_000;
const VITEST_GUARD_MS = 60 * 60_000;

const USAGE = 'usage: node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs (no arguments)';

const abs = (p) => path.resolve(REPO_ROOT, p);
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');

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

function git(args) {
  const r = spawnSync('git', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true });
  return r.status === 0 ? r.stdout.trim() : null;
}

// ---- DS4, recomputed independently (spec DS4; plan 3.9) -------------------------------------------------------------
// A single-file bundle: the SHA-256 of the file. A directory: one line per regular file below it,
// `<relative path, '/' separators>\t<byte count>\t<SHA-256 hex>\n`, sorted by ordinal UTF-8 order of the path, the
// concatenation hashed. A symbolic link or junction inside the bundle (Node reports a junction as a symbolic link), or
// an entry whose real path leaves the bundle's real path, refuses the hash. Whatever lies above the bundle is resolved
// by the one realpath of the root.

function insideRoot(rootReal, real) {
  const r = path.relative(rootReal.toLowerCase(), real.toLowerCase());
  return r === '' || (!r.startsWith('..') && !path.isAbsolute(r));
}

function ds4(bundle) {
  const top = fs.lstatSync(bundle);
  if (top.isSymbolicLink()) throw new Error(`bundle_link_refused: ${bundle} is a link`);
  if (top.isFile()) return { kind: 'file', entries: [], listingText: null, sha256: sha256(fs.readFileSync(bundle)) };
  const rootReal = fs.realpathSync.native(bundle);
  const entries = [];
  const walk = (dirRel) => {
    for (const d of fs.readdirSync(dirRel === '' ? bundle : path.join(bundle, dirRel), { withFileTypes: true })) {
      const relPath = dirRel === '' ? d.name : `${dirRel}/${d.name}`;
      const p = path.join(bundle, relPath);
      const st = fs.lstatSync(p);
      if (st.isSymbolicLink()) throw new Error(`bundle_link_refused: ${p} is a link`);
      if (!insideRoot(rootReal, fs.realpathSync.native(p))) throw new Error(`bundle_link_refused: ${p} leaves the bundle`);
      if (st.isDirectory()) walk(relPath);
      else if (st.isFile()) {
        const bytes = fs.readFileSync(p);
        entries.push({ path: relPath, bytes: bytes.length, sha256: sha256(bytes) });
      }
    }
  };
  walk('');
  entries.sort((a, b) => Buffer.compare(Buffer.from(a.path, 'utf8'), Buffer.from(b.path, 'utf8')));
  const listingText = entries.map((e) => `${e.path}\t${e.bytes}\t${e.sha256}\n`).join('');
  return { kind: 'directory', entries, listingText, sha256: sha256(Buffer.from(listingText, 'utf8')) };
}

function readJsonOrNull(file) {
  try {
    return JSON.parse(fs.readFileSync(abs(file), 'utf8'));
  } catch {
    return null;
  }
}

async function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`lane-p6-profundum: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }

  // ---- read-only preconditions: nothing is launched or written before these hold -------------------------------------
  let cmakeVersion;
  let head;
  let base;
  let sidecarBefore;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    cmakeVersion = requireTool('cmake', [CMAKE, '--version'], 'cmake version').split(/\r?\n/)[0];
    for (const file of [CHECK_WARNINGS, SYSTEM_LISTING, `${APP_DIR}/${TEST_FILE}`,
      `${APP_DIR}/node_modules/vitest/package.json`, SIDECAR]) {
      if (!fs.existsSync(abs(file))) throw new Error(`${file} missing`);
    }
    head = headCommit();
    base = phaseBase();
    sidecarBefore = sha256File(SIDECAR);
  } catch (err) {
    console.log(`lane-p6-profundum: refused: ${err.message}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });

  // ---- configure if the cache is missing (PD1), then the install lines ---------------------------------------------
  let configure = null;
  let installLines;
  try {
    if (!fs.existsSync(abs(CACHE))) {
      const configureLog = abs(`${OUT}/configure.log`);
      console.log(`configure: "${CMAKE}" ${CONFIGURE_ARGS.join(' ')} (log ${rel(configureLog)})`);
      const r = await runLogged(CMAKE, CONFIGURE_ARGS, { cwd: REPO_ROOT }, configureLog, CONFIGURE_GUARD_MS);
      configure = { command: `"${CMAKE}" ${CONFIGURE_ARGS.join(' ')}`, ...r, log: rel(configureLog) };
      if (r.exitCode !== 0 || r.timedOut) throw new Error(`configure failed (exit ${r.exitCode}${r.timedOut ? ', timed out' : ''}; ${rel(configureLog)})`);
    }
    installLines = checkInstallsOff(CACHE);
  } catch (err) {
    console.log(`lane-p6-profundum: refused: ${err.message}`);
    return 2;
  }

  const status = git(['status', '--porcelain', '--untracked-files=no']);
  const record = {
    script: 'specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs',
    command: 'node specs/krate-demo-phase6/evidence/lane-p6-profundum.mjs',
    task: 'T018 (lane P6; plan §10 row P6)',
    startedAt: new Date().toISOString(),
    head,
    phaseBase: base,
    environment: {
      trackedChanges: status === null ? null : status !== '',
      windowsBuild: os.release(),
      node: process.version,
      cmake: cmakeVersion,
      installLines,
      configure,
    },
    sidecar: { path: SIDECAR, sha256: sidecarBefore },
    binaries: null,
    checks: [],
  };
  const check = (id, title, pass, detail, scs = []) => {
    record.checks.push({ id, title, pass, scs, detail });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}`);
  };

  // ---- 1. listing before --------------------------------------------------------------------------------------------
  const before = listing(`${OUT}/listing-before.json`);
  const haveBefore = before.code === 0 && fs.existsSync(before.file);
  check('listing.before', 'listing of the system locations taken before the build', haveBefore,
    { code: before.code, error: before.error, stdout: before.stdout, stderr: before.stderr });

  if (haveBefore) {
    // ---- 2. one capped build, installs OFF --------------------------------------------------------------------------
    const buildLog = abs(`${OUT}/build.log`);
    console.log(`build: "${CMAKE}" ${BUILD_ARGS.join(' ')} (log ${rel(buildLog)})`);
    const build = await runLogged(CMAKE, BUILD_ARGS, { cwd: REPO_ROOT }, buildLog, BUILD_GUARD_MS);
    const buildText = fs.existsSync(buildLog) ? fs.readFileSync(buildLog, 'utf8') : '';
    record.binaries = { profundum: fileFacts(PROFUNDUM_BINARY), krateDemoHost: fileFacts(HOST_EXE) };
    record.build = { command: `"${CMAKE}" ${BUILD_ARGS.join(' ')}`, ...build, log: rel(buildLog), logTail: tailLines(buildText, 40) };
    const built = build.exitCode === 0 && !build.timedOut && Object.values(record.binaries).every((b) => b.present);
    check('build', `Profundum and krate_demo_host built in ${PHASE_TREE} (exit 0, both present)`, built,
      { exitCode: build.exitCode, timedOut: build.timedOut, wallMs: build.wallMs, binaries: record.binaries });

    const warn = spawnSync(process.execPath, [abs(CHECK_WARNINGS), buildLog], {
      cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20,
    });
    check('build.warnings', `${CHECK_WARNINGS} on the build log exits 0`, warn.status === 0,
      { exitCode: warn.status, output: tailLines(`${warn.stdout ?? ''}${warn.stderr ?? ''}`, 40) });

    if (built) {
      // ---- 3. metadata-profundum.test.ts through vitest, evidence to a fresh temp directory (PD17) ------------------
      const evidenceDir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p6-evidence-'));
      const vitestLog = abs(`${OUT}/vitest.log`);
      console.log(`vitest: ${VITEST_COMMAND} (cwd ${APP_DIR}, log ${rel(vitestLog)}, evidence ${evidenceDir})`);
      const vitest = await runLogged(VITEST_COMMAND, [], {
        cwd: abs(APP_DIR),
        shell: true, // npm is npm.cmd on Windows; the command is a constant, no argument comes from outside
        env: {
          ...process.env,
          KRATE_DEMO_HOST_EXE: abs(HOST_EXE),
          KRATE_DEMO_PROFUNDUM_VST3: abs(BUNDLE),
          KRATE_DEMO_METADATA_EVIDENCE_DIR: evidenceDir,
        },
      }, vitestLog, VITEST_GUARD_MS);
      // eslint-disable-next-line no-control-regex -- strips colour codes should vitest emit them into a pipe
      const vitestText = (fs.existsSync(vitestLog) ? fs.readFileSync(vitestLog, 'utf8') : '').replace(/\x1b\[[0-9;]*m/g, '');
      // Vitest's summary line: "Tests  N passed (N)"; a run that skipped or failed a case is a fail, never a pass.
      const testsLine = vitestText.split(/\r?\n/).map((l) => l.trim()).find((l) => /^Tests\s+/.test(l)) ?? null;
      const passed = testsLine ? Number((/(\d+) passed/.exec(testsLine) ?? [])[1] ?? 0) : 0;
      const vitestPass = vitest.exitCode === 0 && !vitest.timedOut && testsLine !== null && passed > 0
        && !/failed|skipped|todo/.test(testsLine);
      record.vitest = { command: VITEST_COMMAND, cwd: APP_DIR, ...vitest, log: rel(vitestLog), testsLine, logTail: tailLines(vitestText, 30) };
      check('vitest.metadata-profundum', `${TEST_FILE}: exit 0, every case passed, none skipped`, vitestPass,
        { exitCode: vitest.exitCode, timedOut: vitest.timedOut, testsLine }, TEST_SCS);

      const produced = fs.readdirSync(evidenceDir);
      const missing = EVIDENCE_FILES.filter((f) => !produced.includes(f));
      for (const f of EVIDENCE_FILES) {
        if (produced.includes(f)) fs.copyFileSync(path.join(evidenceDir, f), abs(`${OUT}/${f}`));
      }
      record.evidence = { dir: evidenceDir, copied: EVIDENCE_FILES.filter((f) => produced.includes(f)), missing,
        notCopied: produced.filter((f) => !EVIDENCE_FILES.includes(f)) };
      fs.rmSync(evidenceDir, { recursive: true, force: true });
      check('evidence', `the test wrote ${EVIDENCE_FILES.join(', ')} to KRATE_DEMO_METADATA_EVIDENCE_DIR`,
        missing.length === 0, record.evidence);

      // ---- 4. the independent DS4 recomputation (SC-009) -------------------------------------------------------------
      let recomputed = null;
      let hashError = null;
      try {
        recomputed = ds4(abs(BUNDLE));
      } catch (err) {
        hashError = err.message;
      }
      const pluginBuild = readJsonOrNull(`${OUT}/plugin-build.json`);
      const snapshot = readJsonOrNull(`${OUT}/plugin-metadata.json`);
      const buildFileHash = pluginBuild?.bundleSha256 ?? null;
      const snapshotHash = snapshot?.build?.bundleSha256 ?? null;
      const hashPass = recomputed !== null && buildFileHash === recomputed.sha256 && snapshotHash === recomputed.sha256;
      writeJson(`${OUT}/bundle-hash.json`, {
        bundle: BUNDLE,
        definition: 'spec DS4: <relative path>\\t<byte count>\\t<sha256>\\n per regular file, ordinal UTF-8 order, hashed',
        kind: recomputed?.kind ?? null,
        listing: recomputed?.entries ?? null,
        error: hashError,
        recomputedSha256: recomputed?.sha256 ?? null,
        pluginBuildSha256: buildFileHash,
        snapshotBuildSha256: snapshotHash,
        equal: hashPass,
      });
      check('bundle-hash.independent',
        'the lane\'s DS4 recomputation equals plugin-build.json bundleSha256 and the snapshot\'s build.bundleSha256',
        hashPass, { recomputed: recomputed?.sha256 ?? null, error: hashError, pluginBuild: buildFileHash, snapshot: snapshotHash },
        ['SC-009']);
    }

    // ---- 5. listing after and the comparison (always, once a listing before exists) ----------------------------------
    const after = listing(`${OUT}/listing-after.json`);
    const haveAfter = after.code === 0 && fs.existsSync(after.file);
    const compare = haveAfter ? compareListings(before.file, after.file) : { identical: false, lines: ['listing after not taken'] };
    record.listingCompare = compare;
    check('listing', 'the system locations are identical before and after the lane (compareListings identical)',
      compare.identical, { after: { code: after.code, stdout: after.stdout, stderr: after.stderr }, compare: compare.lines });
  }

  // The sidecar the record names is the one the lane ran on (lane U6 relies on it).
  const sidecarAfter = fs.existsSync(abs(SIDECAR)) ? sha256File(SIDECAR) : null;
  check('sidecar.unchanged', `${SIDECAR} unchanged while the lane ran`, sidecarAfter === sidecarBefore,
    { before: sidecarBefore, after: sidecarAfter });

  // ---- records ----------------------------------------------------------------------------------------------------
  record.finishedAt = new Date().toISOString();
  const lanePass = record.checks.every((c) => c.pass);
  // An SC passes only when every check that names it ran and passed, and every lane-wide check (build, warnings,
  // evidence, listings, sidecar) passed too.
  const laneWide = record.checks.filter((c) => c.scs.length === 0).every((c) => c.pass);
  record.sc = Object.fromEntries(LANE_SCS.map((sc) => {
    const own = record.checks.filter((c) => c.scs.includes(sc));
    return [sc, own.length > 0 && laneWide && own.every((c) => c.pass) ? 'pass' : 'fail'];
  }));
  record.pass = lanePass;
  const failed = record.checks.filter((c) => !c.pass).map((c) => c.id);
  record.lastLine = lanePass
    ? `lane-p6-profundum: PASS ${record.checks.length}/${record.checks.length} checks (build clean, metadata-profundum green, bundle hash independent, listings identical)`
    : `lane-p6-profundum: FAIL ${failed.join(', ')}`;
  writeJson(`${OUT}/result.json`, record);
  console.log(`record ${OUT}/result.json`);
  console.log(record.lastLine);
  return lanePass ? 0 : 1;
}

process.exitCode = await main(process.argv.slice(2));
