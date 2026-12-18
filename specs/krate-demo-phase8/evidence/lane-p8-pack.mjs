// lane-p8-pack.mjs -- lane P8: the Profundum authoring pack from a fresh build (specs/krate-demo-phase8 tasks.md T042;
// plan section 10 row P8, binding; spec SC-014 and "Lanes that need the user or the main loop", lane P8). Its pass rule
// is checkLaneP8Record (lane-common.mjs, PD12; self-tested by lane-t8-trial.mjs --self-test, SC-028). Run by the main
// loop, unattended, nothing else running; never by an agent (an agent runs only --check). Reads no stdin, asks nothing,
// opens no socket.
//
// Usage:
//   node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs           the lane (builds Profundum and krate_demo_host)
//   node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs --check   the pass rule over the record (SC-014)
//
// Preconditions of the lane (plan section 10 row P8 "Who / what first"), all read-only; a failed one exits 2 naming the
// reason before anything is launched or written: busyMachine() null; "C:/Program Files/CMake/bin/cmake.exe" answers;
// build/krate-demo-probes/CMakeCache.txt exists and checkInstallsOff passes (both install lines OFF: the build installs
// nothing, so the user unloads nothing); apps/krate-demo/node_modules exists; the inputs the steps read exist; HEAD and
// the phase base (records/start.md) resolve.
// Steps, in plan section 10's order:
//   1. the system-location listing before (Phase 3's system-listing.mjs through listing());
//   2. one capped build "C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release
//      --target Profundum krate_demo_host -- -m:2 /nr:false to build.log, then node tools/check-build-warnings.js;
//   3. in a fresh mkdtemp scratch directory under os.tmpdir(), with TEMP / TMP pointed into it for every child, through
//      node apps/krate-demo/src/cli/main.ts: init <scratch>/project --module <build-tree Profundum.vst3>, metadata
//      --host <build-tree krate_demo_host.exe> --sidecar plugins/profundum/demo/metadata.json, export-pack --out
//      <scratch>; the three commands' output to export.txt (scratch and repository paths written as <scratch> and
//      <repo>), export-pack's stdout unchanged to pack-listing.txt;
//   4. in-process, from apps/krate-demo/src: validateCatalogShape on the pack's catalog.json; validateDemo of every pack
//      example against the fresh snapshot, 0 findings / 0 omitted / 0 review items; checkCatalogComplete against
//      tables(<fresh snapshot>); canonicalJson(fresh.authoring) === canonicalJson(<fixture copy>.authoring) (the
//      committed copy apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata.json); the pack's FORMAT.md,
//      AUTHORING.md and examples equal to the working-tree sources; no pack file holds a CR byte (PD14);
//   5. the listing after (taken whenever the listing before was, even after a failed step) and compareListings;
//   6. the scratch directory removed.
// Record specs/krate-demo-phase8/evidence/records/lane-p8/ (replaced by each run that passes the preconditions):
// build.log, export.txt, pack-listing.txt, checks.json, listing-before.json, listing-after.json and result.json (HEAD,
// phase base, pass, lastLine, pluginId, bundleSha256 (plugin-build.json's DS4 hash), snapshotSha256 (the fresh
// snapshot's bytes) and packFiles: every pack file's SHA-256 by its '/'-separated pack path). Last line
// `lane-p8-pack: PASS <n>/<n> checks`.
//
// --check: checkLaneP8Record(result.json, committedBytes): `pass` is true and every recorded source hash (FORMAT.md,
// AUTHORING.md, each example) equals the committed file's (git cat-file --filters HEAD:<path>, lane U6's form).
//
// Safety (plan section 6): Profundum is loaded only from the build tree by explicit path (init refuses a system VST3
// folder); the phase tree's cache has both install lines OFF, so the build installs nothing; the listings before and
// after prove that no system VST3 folder, %PROGRAMDATA%\Krate Audio or settings location changed. The lane writes only
// its record directory and its scratch directory (removed at the end). Spawns only cmake, node and (through
// lane-common) git, tasklist, pwsh.
//
// Exit codes: 0 every check passed / --check passed; 1 a step or check failed (each reason printed); 2 usage, a failed
// precondition (nothing built, nothing written) or, with --check, no record.

import { spawn, spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import {
  busyMachine, checkInstallsOff, checkLaneP8Record, committedBytes, compareListings, headCommit, listing, PHASE_TREE,
  phaseBase, RECORDS_DIR, REPO_ROOT, requireTool, writeJson,
} from './lane-common.mjs';

const PLUGIN = 'profundum';
const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const BUILD_ARGS = ['--build', PHASE_TREE, '--config', 'Release', '--target', 'Profundum', 'krate_demo_host', '--',
  '-m:2', '/nr:false'];
const CACHE = `${PHASE_TREE}/CMakeCache.txt`;
const BUNDLE = `${PHASE_TREE}/VST3/Release/Profundum.vst3`; // explicit build-tree path, never a system folder
const PROFUNDUM_BINARY = `${BUNDLE}/Contents/x86_64-win/Profundum.vst3`;
const HOST_EXE = `${PHASE_TREE}/bin/Release/krate_demo_host.exe`;
const SIDECAR = `plugins/${PLUGIN}/demo/metadata.json`;
const APP_DIR = 'apps/krate-demo';
const CLI = `${APP_DIR}/src/cli/main.ts`;   // package.json scripts["krate-demo"]
const AUTHORING_DIR = `${APP_DIR}/authoring`;
const EXAMPLES_DIR = `${AUTHORING_DIR}/examples/${PLUGIN}`;
const FIXTURE_SNAPSHOT = `${APP_DIR}/tests/fixtures/demo-files/${PLUGIN}/plugin-metadata.json`;
const CHECK_WARNINGS = 'tools/check-build-warnings.js';
const PACK_DIR = `${PLUGIN}-authoring-pack`;
const OUT = `${RECORDS_DIR}/lane-p8`;
const RESULT = `${OUT}/result.json`;
const SCRATCH_PREFIX = 'krate-demo-lane-p8-';

const BUILD_GUARD_MS = 180 * 60_000; // hang guards, not timing bars
const CLI_GUARD_MS = 60 * 60_000;

const USAGE = 'usage: node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs [--check]';

const abs = (p) => path.resolve(REPO_ROOT, p);
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const sha256 = (bytes) => crypto.createHash('sha256').update(bytes).digest('hex');
const tailLines = (text, n) => text.split(/\r?\n/).filter((l) => l.trim() !== '').slice(-n);
const message = (err) => (err instanceof Error ? err.message : String(err));

/** A copy of base with each override set, every letter case of an overridden name dropped (one Windows spelling). */
function envWith(base, overrides) {
  const drop = new Set(Object.keys(overrides).map((n) => n.toUpperCase()));
  return { ...Object.fromEntries(Object.entries(base).filter(([n]) => !drop.has(n.toUpperCase()))), ...overrides };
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

/** Every regular file below dir as { '<relative path, / separators>': bytes }, in ordinal (UTF-16) path order. */
function readTree(dir) {
  const files = {};
  const walk = (d, prefix) => {
    for (const e of fs.readdirSync(d, { withFileTypes: true })) {
      const p = prefix === '' ? e.name : `${prefix}/${e.name}`;
      if (e.isDirectory()) walk(path.join(d, e.name), p);
      else if (e.isFile()) files[p] = fs.readFileSync(path.join(d, e.name));
    }
  };
  walk(dir, '');
  return Object.fromEntries(Object.keys(files).sort().map((k) => [k, files[k]]));
}

/** The names of the regular files directly in dir, ordinal order; [] when dir is missing. */
function fileNames(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir, { withFileTypes: true }).filter((e) => e.isFile()).map((e) => e.name).sort();
}

// ---- --check ---------------------------------------------------------------------------------------------------------

function checkCommand() {
  if (!fs.existsSync(abs(RESULT))) {
    console.log(`lane-p8-pack: refused: ${RESULT} missing (no lane P8 record; the main loop runs node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs)`);
    return 2;
  }
  let result;
  try {
    result = JSON.parse(fs.readFileSync(abs(RESULT), 'utf8'));
  } catch (err) {
    console.log(`FAIL ${RESULT} is not JSON: ${message(err)}`);
    console.log('lane-p8-pack --check: FAIL');
    return 1;
  }
  const problems = checkLaneP8Record(result, committedBytes);
  for (const p of problems) console.log(`FAIL ${p}`);
  if (problems.length > 0) {
    console.log(`lane-p8-pack --check: FAIL ${problems.length} problems`);
    return 1;
  }
  console.log(`lane-p8-pack --check: PASS (record ${RESULT}, HEAD ${result.head ?? 'unknown'}; every recorded source hash equals the committed file's)`);
  return 0;
}

// ---- the lane ----------------------------------------------------------------------------------------------------------

async function laneCommand() {
  // ---- read-only preconditions: nothing is launched or written before these hold ---------------------------------------
  let cmakeVersion;
  let installLines;
  let head;
  let base;
  try {
    const busy = busyMachine();
    if (busy) throw new Error(`the machine is busy: ${busy}`);
    cmakeVersion = requireTool('cmake', [CMAKE, '--version'], 'cmake version').split(/\r?\n/)[0];
    if (!fs.existsSync(abs(CACHE))) throw new Error(`${CACHE} missing: configure the tree as lane P6 did`);
    try {
      installLines = checkInstallsOff(CACHE);
    } catch (err) {
      throw new Error(`${message(err)}: configure the tree as lane P6 did`);
    }
    if (!fs.existsSync(abs(`${APP_DIR}/node_modules`))) throw new Error(`${APP_DIR}/node_modules missing (npm ci in ${APP_DIR})`);
    for (const file of [CHECK_WARNINGS, CLI, SIDECAR, FIXTURE_SNAPSHOT, `${AUTHORING_DIR}/FORMAT.md`,
      `${AUTHORING_DIR}/AUTHORING.md`, EXAMPLES_DIR]) {
      if (!fs.existsSync(abs(file))) throw new Error(`${file} missing`);
    }
    head = headCommit();
    base = phaseBase();
  } catch (err) {
    console.log(`lane-p8-pack: refused: ${message(err)}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(OUT), { recursive: true });

  const record = {
    script: 'specs/krate-demo-phase8/evidence/lane-p8-pack.mjs',
    command: 'node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs',
    task: 'T042 (lane P8; plan section 10 row P8; SC-014)',
    startedAt: new Date().toISOString(),
    head,
    phaseBase: base,
    pass: false,
    lastLine: null,
    pluginId: PLUGIN,
    bundleSha256: null,
    snapshotSha256: null,
    packFiles: {},
    environment: { windowsBuild: os.release(), node: process.version, cmake: cmakeVersion, installLines },
  };
  const checks = [];
  const check = (id, title, pass, detail = null) => {
    checks.push({ id, title, pass: Boolean(pass), detail });
    console.log(`${pass ? 'PASS' : 'FAIL'} ${id}: ${title}`);
  };

  // ---- 1. listing before ------------------------------------------------------------------------------------------------
  const before = listing(`${OUT}/listing-before.json`);
  const haveBefore = before.code === 0 && fs.existsSync(before.file);
  check('listing.before', 'listing of the system locations taken before the build', haveBefore,
    { code: before.code, error: before.error, stdout: before.stdout, stderr: before.stderr });

  if (haveBefore) {
    // ---- 2. one capped build, installs OFF ----------------------------------------------------------------------------
    const buildLog = abs(`${OUT}/build.log`);
    console.log(`build: "${CMAKE}" ${BUILD_ARGS.join(' ')} (log ${rel(buildLog)})`);
    const build = await runLogged(CMAKE, BUILD_ARGS, { cwd: REPO_ROOT }, buildLog, BUILD_GUARD_MS);
    const buildText = fs.existsSync(buildLog) ? fs.readFileSync(buildLog, 'utf8') : '';
    const present = [PROFUNDUM_BINARY, HOST_EXE].filter((f) => fs.existsSync(abs(f)));
    const built = build.exitCode === 0 && !build.timedOut && present.length === 2;
    check('build', `Profundum and krate_demo_host built in ${PHASE_TREE} (exit 0, both present)`, built,
      { ...build, present, logTail: tailLines(buildText, 40) });

    const warn = spawnSync(process.execPath, [abs(CHECK_WARNINGS), buildLog], {
      cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20,
    });
    check('build.warnings', `${CHECK_WARNINGS} on the build log exits 0`, warn.status === 0,
      { exitCode: warn.status, output: tailLines(`${warn.stdout ?? ''}${warn.stderr ?? ''}`, 40) });

    if (built) {
      // ---- 3. init, metadata, export-pack in a scratch directory ------------------------------------------------------
      const scratch = fs.mkdtempSync(path.join(os.tmpdir(), SCRATCH_PREFIX));
      try {
        await packSteps(scratch, record, check);
      } catch (err) {
        check('lane.defect', 'the in-process steps ran without an exception', false, { error: message(err) });
      }

      // ---- 5. listing after and the comparison ------------------------------------------------------------------------
      listingAfter(before, check);

      // ---- 6. scratch removed -----------------------------------------------------------------------------------------
      fs.rmSync(scratch, { recursive: true, force: true });
      check('scratch.removed', 'the scratch directory is removed', !fs.existsSync(scratch));
    } else {
      listingAfter(before, check);
    }
  }

  // ---- records ----------------------------------------------------------------------------------------------------
  record.finishedAt = new Date().toISOString();
  record.pass = checks.length > 0 && checks.every((c) => c.pass);
  const failed = checks.filter((c) => !c.pass).map((c) => c.id);
  record.lastLine = record.pass
    ? `lane-p8-pack: PASS ${checks.length}/${checks.length} checks`
    : `lane-p8-pack: FAIL ${failed.join(', ')}`;
  writeJson(`${OUT}/checks.json`, checks);
  writeJson(RESULT, record);
  console.log(`record ${RESULT}`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

function listingAfter(before, check) {
  const after = listing(`${OUT}/listing-after.json`);
  const haveAfter = after.code === 0 && fs.existsSync(after.file);
  const compare = haveAfter ? compareListings(before.file, after.file) : { identical: false, lines: ['listing after not taken'] };
  check('listing', 'the system locations are identical before and after the lane (compareListings identical)',
    compare.identical, { after: { code: after.code, stdout: after.stdout, stderr: after.stderr }, compare: compare.lines });
}

// Step 3 and step 4: the three commands in the scratch directory, then the in-process checks on the pack.
async function packSteps(scratch, record, check) {
  const tmp = path.join(scratch, 'tmp');
  fs.mkdirSync(tmp);
  const env = envWith(process.env, { TEMP: tmp, TMP: tmp });
  const project = path.join(scratch, 'project');
  const redact = (text) => [[scratch, '<scratch>'], [REPO_ROOT, '<repo>']]
    .reduce((t, [from, to]) => t.split(from).join(to).split(from.split(path.sep).join('/')).join(to), text);

  const transcript = [];
  const cli = (id, args) => {
    const r = spawnSync(process.execPath, [abs(CLI), ...args], {
      cwd: REPO_ROOT, env, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20, timeout: CLI_GUARD_MS,
    });
    const ok = !r.error && r.status === 0;
    transcript.push(`$ krate-demo ${args.join(' ')}`, `exit ${String(r.status)}${r.error ? ` (${r.error.message})` : ''}`,
      '--- stdout', r.stdout ?? '', '--- stderr', r.stderr ?? '', '');
    fs.writeFileSync(abs(`${OUT}/export.txt`), redact(transcript.join('\n')));
    check(`cli.${id}`, `krate-demo ${id} exits 0`, ok,
      { exitCode: r.status, error: r.error ? r.error.message : null, stderr: tailLines(redact(r.stderr ?? ''), 20) });
    return ok ? r.stdout : null;
  };

  if (cli('init', ['init', project, '--module', abs(BUNDLE)]) === null) return;
  if (cli('metadata', ['metadata', project, '--host', abs(HOST_EXE), '--sidecar', abs(SIDECAR)]) === null) return;
  const listingText = cli('export-pack', ['export-pack', project, '--out', scratch]);
  if (listingText === null) return;
  fs.writeFileSync(abs(`${OUT}/pack-listing.txt`), listingText);

  // ---- 4. in-process checks ------------------------------------------------------------------------------------------
  const { validateCatalogShape } = await import('../../../apps/krate-demo/src/authoring/catalog-schema.ts');
  const { checkCatalogComplete } = await import('../../../apps/krate-demo/src/authoring/complete.ts');
  const { readPluginBuild } = await import('../../../apps/krate-demo/src/cli/validation-inputs.ts');
  const { parseSnapshot, readSnapshot } = await import('../../../apps/krate-demo/src/metadata/snapshot.ts');
  const { canonicalJson } = await import('../../../apps/krate-demo/src/project/canonical.ts');
  const { validateDemo } = await import('../../../apps/krate-demo/src/validator/gate.ts');
  const { DEFAULT_RUN_CONFIGURATION } = await import('../../../apps/krate-demo/src/validator/host-profile.ts');
  const { tables } = await import('../../../apps/krate-demo/src/validator/tables.ts');

  const snapshotBytes = fs.readFileSync(path.join(project, 'metadata', 'plugin-metadata.json'));
  const snapshot = parseSnapshot(snapshotBytes, 'the fresh snapshot');
  const snapshotSha256 = sha256(snapshotBytes);
  const pluginBuild = readPluginBuild(project);
  record.snapshotSha256 = snapshotSha256;
  record.bundleSha256 = pluginBuild.bundleSha256;

  const pack = readTree(path.join(scratch, PACK_DIR));
  record.packFiles = Object.fromEntries(Object.entries(pack).map(([p, bytes]) => [p, sha256(bytes)]));
  const exampleNames = Object.keys(pack).filter((p) => p.startsWith('examples/')).map((p) => p.slice('examples/'.length));

  // validateCatalogShape on catalog.json
  let catalog = null;
  let catalogIssues;
  try {
    catalog = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(pack['catalog.json'] ?? new Uint8Array()));
    catalogIssues = validateCatalogShape(catalog);
  } catch (err) {
    catalogIssues = [{ keyword: 'parse', instancePath: '', message: message(err) }];
  }
  check('catalog.shape', 'the pack\'s catalog.json validates against the catalog schema', catalogIssues.length === 0,
    { issues: catalogIssues });

  // every example 0 / 0 / 0 against the fresh snapshot
  check('examples.present', 'the pack holds at least one example', exampleNames.length > 0, { examples: exampleNames });
  const context = { snapshot, snapshotSha256, pluginBuild, runConfiguration: DEFAULT_RUN_CONFIGURATION };
  for (const name of exampleNames) {
    const { report } = validateDemo(pack[`examples/${name}`], context);
    const clean = report.findings.length === 0 && report.omittedFindings === 0 && report.reviewItems.length === 0;
    check(`example.${name}`, `examples/${name}: 0 findings, 0 omitted, 0 review items against the fresh snapshot`, clean, {
      valid: report.valid,
      findings: report.findings.map((f) => `${f.severity} ${f.ruleId} ${f.path}`),
      omittedFindings: report.omittedFindings,
      reviewItems: report.reviewItems.length,
    });
  }

  // checkCatalogComplete against tables(<fresh snapshot>)
  const differences = catalog === null ? null : checkCatalogComplete(catalog, tables(snapshot));
  check('catalog.complete', 'checkCatalogComplete(catalog.json, tables(<fresh snapshot>)) returns no difference',
    differences !== null && differences.length === 0, { differences: differences?.map((d) => d.message) ?? 'no catalog' });

  // the fresh authoring view equals the committed fixture copy's
  const fixture = readSnapshot(abs(FIXTURE_SNAPSHOT));
  const fresh = canonicalJson(snapshot.authoring);
  const committed = canonicalJson(fixture.authoring);
  const membersDiffering = [...new Set([...Object.keys(snapshot.authoring), ...Object.keys(fixture.authoring)])]
    .filter((k) => canonicalJson(snapshot.authoring[k] ?? null) !== canonicalJson(fixture.authoring[k] ?? null)).sort();
  check('authoring.view', `canonicalJson(fresh.authoring) equals canonicalJson(${FIXTURE_SNAPSHOT} authoring)`,
    fresh === committed, { membersDiffering, fixtureSha256: sha256(fs.readFileSync(abs(FIXTURE_SNAPSHOT))) });

  // the pack's FORMAT.md, AUTHORING.md and examples equal the working-tree sources
  const sourceProblems = [];
  for (const name of ['FORMAT.md', 'AUTHORING.md']) {
    const source = fs.readFileSync(abs(`${AUTHORING_DIR}/${name}`));
    if (pack[name] === undefined) sourceProblems.push(`${name} missing from the pack`);
    else if (Buffer.compare(pack[name], source) !== 0) sourceProblems.push(`${name} differs from ${AUTHORING_DIR}/${name}`);
  }
  const sourceExamples = fileNames(abs(EXAMPLES_DIR));
  for (const name of sourceExamples) {
    const bytes = pack[`examples/${name}`];
    if (bytes === undefined) sourceProblems.push(`examples/${name} missing from the pack`);
    else if (Buffer.compare(bytes, fs.readFileSync(abs(`${EXAMPLES_DIR}/${name}`))) !== 0) {
      sourceProblems.push(`examples/${name} differs from ${EXAMPLES_DIR}/${name}`);
    }
  }
  for (const name of exampleNames) if (!sourceExamples.includes(name)) sourceProblems.push(`examples/${name} is not in ${EXAMPLES_DIR}`);
  check('sources.equal', `the pack's FORMAT.md, AUTHORING.md and examples equal the working-tree sources`,
    sourceProblems.length === 0, { problems: sourceProblems });

  // PD14: no CR byte in any pack file
  const withCr = Object.entries(pack).filter(([, bytes]) => bytes.includes(0x0d)).map(([p]) => p);
  check('pack.no-cr', 'no pack file contains a CR byte (PD14)', Object.keys(pack).length > 0 && withCr.length === 0,
    { files: Object.keys(pack).length, withCr });
}

async function main(argv) {
  if (argv.length === 1 && argv[0] === '--check') return checkCommand();
  if (argv.length !== 0) {
    process.stderr.write(`lane-p8-pack: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }
  return laneCommand();
}

process.exitCode = await main(process.argv.slice(2));
