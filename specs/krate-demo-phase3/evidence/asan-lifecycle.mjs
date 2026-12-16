// asan-lifecycle.mjs -- SC-007: the lifecycle cases of krate_demo_fixture_tests under MSVC AddressSanitizer
// (specs/krate-demo-phase3 tasks.md T121; plan §7.4 "SC-007", PD7; spec FR-044, FR-057, SC-007). Record P3-03.
// Agent-run, alone. Reads no stdin, asks nothing, opens no socket, installs nothing (every install switch OFF).
//
// CLI: node specs/krate-demo-phase3/evidence/asan-lifecycle.mjs
//
// Steps, in order (each step's output goes to its own log under F:/tmp/gate/, progress lines to stdout):
//   1. Refuse when the machine is busy (lane-common.mjs busyMachine): nothing is launched.
//   2. Configure build-asan with plan §7.4's command, every time (it updates an existing cache), and require the cache
//      lines it set: ENABLE_ASAN ON, KRATE_PRESENTATION_API ON, VSTWORK_COPY_TO_VST3_FOLDER OFF,
//      VSTWORK_INSTALL_PRESETS OFF, VSTWORK_BUILD_TESTS ON.
//   3. Require that the generated krate_demo_fixture_tests project offers Release|x64 with debug info (ProgramDatabase):
//      a Visual Studio tree of this repo has no RelWithDebInfo (the VST3 SDK and VSTGUI reset the configurations to
//      Debug;Release in their own directories), so under ENABLE_ASAN the root CMakeLists.txt gives Release /Zi
//      (tasks.md T121 ruling 2, 2026-12-16).
//   4. Put the ASan runtime's directory (the directory of the cl.exe the tree was configured with, which holds
//      clang_rt.asan_dynamic-x86_64.dll) first on PATH for the build (catch_discover_tests runs the executable) and
//      the run.
//   5. Build krate_demo_fixture_tests (and its dependencies, the fixture bundle included) in Release, capped: -m:2 and
//      _CL_=/MP6 (the SDK adds an unbounded /MP; two projects at 32 compilers each ran hwy_contrib out of heap, C1002).
//   6. List the cases the filter selects (a listing, no case runs): KrateDemoFixture_DestroyDuringRequests among them.
//   7. Run them through tools/run-gate.js into a fresh --out directory; the last line must be GATE GREEN and its case
//      count must equal the listing's.
//   8. Grep every shard log under --out for "ERROR: AddressSanitizer" (0 lines required) and for "FIXTURE-BUNDLE"
//      (every line names a path containing \VST3\Release\, PD7). The [lifecycle] cases build the fixture in
//      process and print no FIXTURE-BUNDLE line, so 0 lines is the expected result and is recorded as such (tasks.md
//      T121 ruling, 2026-12-16).
//   9. Write specs/krate-demo/probes/records/P3-03/asan.json (also on a failure, with the failing step named).
//
// Not required (same ruling): build-asan/VST3/Release/KrateDemoFixture.vst3; the [lifecycle] cases load the fixture in
// process. The record lists the fixture bundles found under build-asan/VST3/ for information.
//
// Deviations from the task's command line, with reasons:
//   - The filter carries ~[performance]~[perf]~[benchmark]~[!benchmark]: tools/run-gate.js refuses a filter whose
//     terms do not exclude timing cases (run-gate.js:91-93). No lifecycle case carries those tags, so the selection
//     is the same.
//   - --base a7bcea25 (tasks.md:8, the phase's base for every scope): run-gate.js's default --scope affected measures
//     from HEAD, which names nothing once the phase is committed (run-gate.js:137-139). Step 7 also requires the
//     gate's case count to equal step 6's listing, so a narrowed run is red.
//   - --share 4 (tasks.md rule 7: gates take --share 4).
//
// Exit codes: 0 every requirement held; 1 a requirement failed (the last line names it); 2 a busy machine or a missing
// input (nothing launched).

import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { busyMachine, REPO_ROOT, writeJson } from './lane-common.mjs';

const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const TREE = path.join(REPO_ROOT, 'build-asan');
const CONFIG = 'Release';
const TARGET = 'krate_demo_fixture_tests';
const BIN = path.join(TREE, 'bin', CONFIG);
const BUNDLE = path.join(TREE, 'VST3', CONFIG, 'KrateDemoFixture.vst3');
const LOG_ROOT = 'F:/tmp/gate';
const OUT = `${LOG_ROOT}/krate-demo-phase3-asan`;
const CONFIGURE_LOG = `${LOG_ROOT}/krate-demo-phase3-asan-configure.log`;
const BUILD_LOG = `${LOG_ROOT}/krate-demo-phase3-asan-build.log`;
const GATE_LOG = `${LOG_ROOT}/krate-demo-phase3-asan-gate.log`;
const RECORD = path.join(REPO_ROOT, 'specs', 'krate-demo', 'probes', 'records', 'P3-03', 'asan.json');
const FILTER = '[krate-demo][lifecycle]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]';
const SCOPE_BASE = 'a7bcea25';
const REQUIRED_CASE = 'KrateDemoFixture_DestroyDuringRequests';
const ASAN_DLL = 'clang_rt.asan_dynamic-x86_64.dll';
const BUNDLE_DIR_MARK = `\\VST3\\${CONFIG}\\`;

// Plan §7.4 "SC-007", verbatim apart from the absolute cmake path.
const CONFIGURE_ARGS = ['-S', '.', '-B', 'build-asan', '-G', 'Visual Studio 17 2022', '-A', 'x64', '-DENABLE_ASAN=ON',
  '-DKRATE_PRESENTATION_API=ON', '-DVSTWORK_COPY_TO_VST3_FOLDER=OFF', '-DVSTWORK_INSTALL_PRESETS=OFF',
  '-DVSTWORK_BUILD_TESTS=ON'];
const REQUIRED_CACHE_LINES = ['ENABLE_ASAN:BOOL=ON', 'KRATE_PRESENTATION_API:BOOL=ON',
  'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF', 'VSTWORK_INSTALL_PRESETS:BOOL=OFF', 'VSTWORK_BUILD_TESTS:BOOL=ON'];
const BUILD_ARGS = ['--build', 'build-asan', '--config', CONFIG, '--target', TARGET, '--', '-m:2', '/nr:false'];
const GATE_ARGS = ['tools/run-gate.js', '--share', '4', '--base', SCOPE_BASE, '--bin', `build-asan/bin/${CONFIG}`,
  '--filter', FILTER, '--out', OUT, TARGET];

const record = {
  script: 'specs/krate-demo-phase3/evidence/asan-lifecycle.mjs',
  task: 'T121',
  probe: 'P3-03',
  covers: ['FR-044', 'FR-057', 'SC-007'],
  startedAt: new Date().toISOString(),
  tree: 'build-asan',
  config: CONFIG,
  pass: false,
  failedStep: null,
  reason: null,
  steps: {},
  wallClockS: {},
};
const t0 = Date.now();
const rel = (p) => path.relative(REPO_ROOT, p).split(path.sep).join('/');
const say = (line) => console.log(line);

function finish(code, failedStep = null, reason = null) {
  record.pass = code === 0;
  record.failedStep = failedStep;
  record.reason = reason;
  record.wallClockS.total = (Date.now() - t0) / 1000;
  record.finishedAt = new Date().toISOString();
  writeJson(RECORD, record);
  say(code === 0
    ? `ASAN-LIFECYCLE PASS: ${record.steps.gate?.gateLine ?? ''} | record ${rel(RECORD)}`
    : `ASAN-LIFECYCLE FAIL at ${failedStep}: ${reason} | record ${rel(RECORD)}`);
  process.exit(code);
}

// Runs one command with its output (stdout and stderr, in order of arrival) written to a log; resolves with the exit
// code and the log's last non-empty line.
function runToLog(cmd, args, log, env = process.env) {
  return new Promise((resolve) => {
    fs.mkdirSync(path.dirname(log), { recursive: true });
    const fd = fs.openSync(log, 'w');
    fs.writeSync(fd, `> "${cmd}" ${args.map((a) => (/[\s"]/.test(a) ? JSON.stringify(a) : a)).join(' ')}\n`);
    const started = Date.now();
    const child = spawn(cmd, args, { cwd: REPO_ROOT, env, windowsHide: true });
    let tail = '';
    const onData = (d) => {
      fs.writeSync(fd, d);
      tail = (tail + d.toString('utf8')).slice(-8192);
    };
    child.stdout.on('data', onData);
    child.stderr.on('data', onData);
    const done = (rc) => {
      fs.writeSync(fd, `\nEXIT=${rc}\n`);
      fs.closeSync(fd);
      const lines = tail.split(/\r?\n/).map((l) => l.trim()).filter((l) => l !== '');
      resolve({ rc, lastLine: lines[lines.length - 1] ?? '', wallS: (Date.now() - started) / 1000 });
    };
    child.on('close', done);
    child.on('error', (err) => { fs.writeSync(fd, `${err}\n`); done(-1); });
  });
}

// ---- 1. busy machine -----------------------------------------------------------------------------------------------
let busy;
try {
  busy = busyMachine();
} catch (err) {
  say(`ASAN-LIFECYCLE REFUSED: ${err.message}`);
  process.exit(2);
}
if (busy) {
  say(`ASAN-LIFECYCLE REFUSED: the machine is busy (${busy}); nothing launched`);
  process.exit(2);
}
if (!fs.existsSync(CMAKE)) {
  say(`ASAN-LIFECYCLE REFUSED: ${CMAKE} missing; nothing launched`);
  process.exit(2);
}

// ---- 2. configure --------------------------------------------------------------------------------------------------
say(`configure: ${CONFIGURE_LOG}`);
const configure = await runToLog(CMAKE, CONFIGURE_ARGS, CONFIGURE_LOG);
record.steps.configure = { command: [CMAKE, ...CONFIGURE_ARGS], log: CONFIGURE_LOG, exit: configure.rc, lastLine: configure.lastLine };
record.wallClockS.configure = configure.wallS;
if (configure.rc !== 0) finish(1, 'configure', `cmake configure exited ${configure.rc} (${configure.lastLine})`);

const cacheFile = path.join(TREE, 'CMakeCache.txt');
const cacheLines = fs.readFileSync(cacheFile, 'utf8').split(/\r?\n/);
const cacheHits = REQUIRED_CACHE_LINES.map((want) => {
  const index = cacheLines.findIndex((l) => l.trim() === want);
  return { want, line: index < 0 ? null : index + 1 };
});
const sanitizerLine = cacheLines.findIndex((l) => l.startsWith('SMTG_ENABLE_ADDRESS_SANITIZER:'));
record.steps.configure.cache = {
  file: rel(cacheFile),
  required: cacheHits,
  smtgEnableAddressSanitizer: sanitizerLine < 0 ? null : { line: sanitizerLine + 1, text: cacheLines[sanitizerLine] },
};
const missingCache = cacheHits.filter((h) => h.line === null).map((h) => h.want);
if (missingCache.length > 0) finish(1, 'configure', `CMakeCache.txt lacks ${missingCache.join(', ')}`);

// ---- 3. the configuration exists in the generated project ----------------------------------------------------------
const vcxproj = path.join(TREE, 'apps', 'krate-demo', 'fixture-plugin', 'tests', `${TARGET}.vcxproj`);
if (!fs.existsSync(vcxproj)) finish(1, 'configurations', `${rel(vcxproj)} was not generated`);
const offered = [...new Set([...fs.readFileSync(vcxproj, 'utf8').matchAll(/<ProjectConfiguration Include="([^"|]+)\|x64"/g)]
  .map((m) => m[1]))];
record.steps.configurations = { project: rel(vcxproj), offered };
if (!offered.includes(CONFIG)) finish(1, 'configurations', `${rel(vcxproj)} offers only ${offered.join(', ')}`);
const releaseBlock = /<ItemDefinitionGroup Condition="'\$\(Configuration\)\|\$\(Platform\)'=='Release\|x64'">([\s\S]*?)<\/ItemDefinitionGroup>/
  .exec(fs.readFileSync(vcxproj, 'utf8'));
record.steps.configurations.releaseDebugInfo =
  Boolean(releaseBlock && /<DebugInformationFormat>ProgramDatabase</.test(releaseBlock[1]));
if (!record.steps.configurations.releaseDebugInfo) {
  finish(1, 'configurations', `${rel(vcxproj)}: Release|x64 has no ProgramDatabase debug info (root CMakeLists.txt ENABLE_ASAN block)`);
}

// ---- 4. ASan runtime on PATH ---------------------------------------------------------------------------------------
const compilerFiles = fs.readdirSync(path.join(TREE, 'CMakeFiles'), { withFileTypes: true })
  .filter((e) => e.isDirectory())
  .map((e) => path.join(TREE, 'CMakeFiles', e.name, 'CMakeCXXCompiler.cmake'))
  .filter((f) => fs.existsSync(f));
let compiler = null;
for (const f of compilerFiles) {
  const m = /^set\(CMAKE_CXX_COMPILER "([^"]+)"\)/m.exec(fs.readFileSync(f, 'utf8'));
  if (m) { compiler = m[1]; break; }
}
if (!compiler) finish(1, 'asan-runtime', 'no CMAKE_CXX_COMPILER in build-asan/CMakeFiles/*/CMakeCXXCompiler.cmake');
const runtimeDir = path.dirname(path.resolve(compiler));
const runtimeDll = path.join(runtimeDir, ASAN_DLL);
record.steps.asanRuntime = { compiler, dll: runtimeDll, exists: fs.existsSync(runtimeDll) };
if (!record.steps.asanRuntime.exists) finish(1, 'asan-runtime', `${runtimeDll} missing`);
const pathKey = Object.keys(process.env).find((k) => k.toUpperCase() === 'PATH') ?? 'PATH';
const env = { ...process.env, [pathKey]: `${runtimeDir}${path.delimiter}${process.env[pathKey] ?? ''}` };

// ---- 5. build ------------------------------------------------------------------------------------------------------
say(`build: ${BUILD_LOG}`);
const build = await runToLog(CMAKE, BUILD_ARGS, BUILD_LOG, { ...env, _CL_: '/MP6' });
record.steps.build = { command: [CMAKE, ...BUILD_ARGS], log: BUILD_LOG, exit: build.rc, lastLine: build.lastLine };
record.wallClockS.build = build.wallS;
if (build.rc !== 0) finish(1, 'build', `cmake --build exited ${build.rc} (${build.lastLine})`);
const exe = path.join(BIN, `${TARGET}.exe`);
if (!fs.existsSync(exe)) finish(1, 'build', `${rel(exe)} missing after the build`);
// Information only (T121 ruling): no bundle is required; the [lifecycle] cases load the fixture in process.
const vst3Root = path.join(TREE, 'VST3');
const bundlesFound = fs.existsSync(vst3Root)
  ? fs.readdirSync(vst3Root, { withFileTypes: true }).filter((e) => e.isDirectory())
    .map((e) => path.join(vst3Root, e.name, 'KrateDemoFixture.vst3')).filter((p) => fs.existsSync(p)).map(rel)
  : [];
record.steps.build.bundle = { configPath: rel(BUNDLE), configPathExists: fs.existsSync(BUNDLE), required: false,
  found: bundlesFound };

// ---- 6. listing ----------------------------------------------------------------------------------------------------
const listing = spawnSync(exe, [FILTER, '--list-tests', '--verbosity', 'quiet', '--order', 'decl'],
  { cwd: REPO_ROOT, env, encoding: 'utf8', windowsHide: true, timeout: 120000 });
const listed = listing.status === 0
  ? listing.stdout.split(/\r?\n/).map((l) => l.trim()).filter((l) => l !== '')
  : [];
record.steps.listing = { filter: FILTER, exit: listing.status, cases: listed };
if (listing.status !== 0) finish(1, 'listing', `${rel(exe)} --list-tests exited ${listing.status}`);
if (!listed.includes(REQUIRED_CASE)) finish(1, 'listing', `the filter does not select ${REQUIRED_CASE}`);

// ---- 7. gate -------------------------------------------------------------------------------------------------------
fs.rmSync(OUT, { recursive: true, force: true });   // no shard log of an earlier run reaches the greps
say(`gate: ${GATE_LOG}`);
const gate = await runToLog(process.execPath, GATE_ARGS, GATE_LOG, env);
const gateCases = /\bkrate_demo_fixture_tests cases=(\d+)/.exec(gate.lastLine);
record.steps.gate = { command: ['node', ...GATE_ARGS], log: GATE_LOG, out: OUT, exit: gate.rc, gateLine: gate.lastLine,
  cases: gateCases ? Number(gateCases[1]) : null };
record.wallClockS.gate = gate.wallS;
if (gate.rc !== 0 || !gate.lastLine.startsWith('GATE GREEN')) finish(1, 'gate', `run-gate.js: ${gate.lastLine}`);
if (record.steps.gate.cases !== listed.length) {
  finish(1, 'gate', `the gate ran ${record.steps.gate.cases} case(s), the listing has ${listed.length}`);
}

// ---- 8. greps ------------------------------------------------------------------------------------------------------
const shardLogs = fs.readdirSync(OUT).filter((f) => f.endsWith('.log')).sort();
const asanLines = [];
const bundleLines = [];
for (const f of shardLogs) {
  fs.readFileSync(path.join(OUT, f), 'utf8').split(/\r?\n/).forEach((line, i) => {
    if (line.includes('ERROR: AddressSanitizer')) asanLines.push({ log: f, line: i + 1, text: line.trim() });
    const b = /FIXTURE-BUNDLE (.+)$/.exec(line);
    if (b) bundleLines.push({ log: f, line: i + 1, path: b[1].trim(), inConfigDir: b[1].includes(BUNDLE_DIR_MARK) });
  });
}
record.steps.greps = {
  shardLogs,
  asan: { pattern: 'ERROR: AddressSanitizer', lines: asanLines.length, hits: asanLines },
  fixtureBundle: {
    pattern: 'FIXTURE-BUNDLE',
    required: `every line names a path containing ${BUNDLE_DIR_MARK}`,
    expected: '0 lines: the [lifecycle] cases build the fixture in process and print no FIXTURE-BUNDLE line',
    lines: bundleLines.length,
    result: bundleLines.length === 0 ? '0 lines (expected)' : `${bundleLines.length} line(s)`,
    outside: bundleLines.filter((b) => !b.inConfigDir).length,
    resolved: [...new Set(bundleLines.map((b) => b.path))],
    hits: bundleLines,
  },
};
if (shardLogs.length === 0) finish(1, 'greps', `no shard log under ${OUT}`);
if (asanLines.length > 0) finish(1, 'greps', `${asanLines.length} "ERROR: AddressSanitizer" line(s), first ${asanLines[0].log}:${asanLines[0].line}`);
if (record.steps.greps.fixtureBundle.outside > 0) finish(1, 'greps', `a FIXTURE-BUNDLE line names a path outside ${BUNDLE_DIR_MARK}`);

finish(0);
