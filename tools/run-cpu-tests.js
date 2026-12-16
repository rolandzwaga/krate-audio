#!/usr/bin/env node
// Run the timing-sensitive tests (CPU budgets, benchmarks, [long] renders) that
// every concurrent gate deliberately excludes.
//
// WHY THIS EXISTS: these cases assert wall-clock against audio time, so any
// competing load inflates the number and produces a false red on code nobody
// touched. Observed twice: "RuinaeVoice SC-002 CPU < 3%" read 3.047 % beside a
// 32-job clang-tidy (passed 5/5 alone), and "Rungler CPU usage is within budget"
// read 0.637 % vs 0.5 % inside a workflow running agents (passed 3/3 alone).
// CI (.github/workflows/ci.yml) and .claude/workflows/*-phase.js therefore filter
// them out with '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]'. This
// script is the other half of that bargain: the one place they DO run.
//
// The isolation guarantee is structural, not advisory -- suites run strictly one
// at a time, in-process, and nothing else may be running while you invoke it.
//
// ISOLATION HAS A SECOND CLAUSE: not concurrently, and not BACK-TO-BACK either.
// Measured on this repo 2026-09-01: running the timing lane continuously drove
// NoiseOrganism's SC-004 (c) from 142,794 to 162,840 ns on identical code (+14 %),
// and successive runs of the same suite failed 1 -> 3 -> 7 cases -- atmosphere,
// seraphis, continuous_body, harmonic_cloud and spectral_morph all went red
// without a line of their code changing, then all went green again after the
// machine idled. Sustained benchmarking heats the package and sustained boost
// clocks drop, so a suite run immediately after another measures the cooldown of
// the previous one. Hence SETTLE_MS between suites; raise it if you see the same
// suite flip verdicts across runs.
//
// CORE PLACEMENT (Windows, hybrid CPUs): on a part with performance and
// efficiency cores the other dominant noise source is the whole process landing
// on an efficiency core. Measured on identical code: EcosystemEngine SC-011 (a)
// read 28 528 ns/block on a performance core and 50 281 ns/block unpinned, a
// 1.76x swing against a 53 333 ns/block ceiling. So on Windows every suite is
// launched through tools/pin-perf-cores.ps1, which pins it to the cores of the
// highest efficiency class (detected, not indexed). Single-class parts, Linux
// and macOS run unpinned. The mask is printed at the top of each suite's log.
//
// Usage: node tools/run-cpu-tests.js [target ...]     (default: all suites)
//        SETTLE_MS=30000 node tools/run-cpu-tests.js  (longer cooldown)
//        node tools/run-cpu-tests.js [--scope affected|all] [--base <ref>] [--no-long] [target ...]
//        --no-long leaves out the [long] renders (minutes each, run strictly one at a time here).
//        node tools/run-cpu-tests.js --bin <dir> [target ...]  (executables from <dir>, default
//        build/windows-x64-release/bin/Release; e.g. --bin build/krate-demo-probes/bin/Release krate_demo_fixture_tests)
//
// ONLY AFFECTED CASES BY DEFAULT (--scope affected): each suite runs only the timing cases whose defining source
// file the change reaches (tools/affected-tests.js; changed vs --base, default HEAD). A suite with none is skipped.
// It is the TIMING reach: state, preset, controller and editor work never seeds it (a changed processor file only when
// every changed line is on the state path); each changed file is printed with "timing: yes/no (reason)".
// Dry run: node tools/affected-tests.js --timing --base <ref>.
// No change at all is a usage error. --scope all runs every timing case and needs a "# gate-all-ok: <reason>"
// comment (tools/hooks/guard-test-scope.js). Under CI the default is --scope all.
//
// STALE OR MISSING BINARIES FAIL, THEY ARE NEVER TIMED (2026-12-07). This script runs whatever is in BIN and builds
// nothing; workflows build in their own lane trees, so BIN can be hours behind the code. A phase-5 timing lane ran
// 85 min on executables older than the commit under test and skipped nine reached suites as "not built".
//   - STALE: an executable older than any source file its selected timing cases compile (the include closure of the
//     case TUs, plus the .cpp beside each header) fails without running. Rebuild it.
//   - NOT BUILT: a missing executable whose test directory holds a timing TU the change reaches (any timing TU under
//     --scope all) fails. A missing suite with no such TU is skipped as before.
// --check reports both and the suites that would run, and runs nothing: use it before a timing lane.

const { spawnSync } = require('child_process');
const fs = require('fs');
const path = require('path');
const affectedTests = require('./affected-tests.js');

// Never add krate_demo_fixture_tests here: it exists only in a KRATE_PRESENTATION_API=ON tree, never in the default BIN,
// so a default run would report it NOT BUILT (specs/krate-demo-phase3 FR-083, PD14). Name it with --bin.
const DEFAULT_TARGETS = [
  'dsp_core_tests', 'dsp_primitives_tests', 'dsp_processors_tests',
  'dsp_systems_tests', 'dsp_effects_tests', 'shared_tests',
  'plugin_tests', 'approval_tests', 'disrumpo_tests', 'ruinae_tests',
  'innexus_tests', 'gradus_tests', 'membrum_tests', 'seraphis_tests',
  'vorago_tests', 'profundum_tests',
];

// Catch2 unions comma-separated tags. [!benchmark] and hidden [.perf] cases are
// excluded from a default run, so they must be named explicitly to run at all.
// Phase 14 R-6: the Vorago preset sweep never shares a CPU run
const ALL_TIMING_FILTER = '[performance],[perf],[.perf],[benchmark],[!benchmark],[long]~[vorago-sweep]';
// --no-long: the timing cases without the multi-minute [long] renders (each alternative excludes them, since a
// [performance] case may also be tagged [long]).
const NO_LONG_FILTER = ['[performance]', '[perf]', '[.perf]', '[benchmark]', '[!benchmark]']
  .map((t) => `${t}~[long]~[vorago-sweep]`).join(',');

const argv = process.argv.slice(2);
const optVal = (name) => { const i = argv.indexOf(name); if (i < 0) return null; const v = argv[i + 1]; argv.splice(i, 2); return v; };
const optFlag = (name) => { const i = argv.indexOf(name); if (i < 0) return false; argv.splice(i, 1); return true; };
const NO_LONG = optFlag('--no-long');
const FILTER = NO_LONG ? NO_LONG_FILTER : ALL_TIMING_FILTER;
const CHECK_ONLY = optFlag('--check');
const BIN = optVal('--bin') || 'build/windows-x64-release/bin/Release';
const SCOPE = optVal('--scope') || (process.env.CI ? 'all' : 'affected');
const BASE = optVal('--base') || 'HEAD';
if (!['affected', 'all'].includes(SCOPE)) { console.log(`usage: --scope must be affected or all, got ${SCOPE}`); process.exit(2); }
const targets = argv.length ? argv : DEFAULT_TARGETS;
let REACH = null;
if (SCOPE === 'affected') {
  // The TIMING reach: state / preset / controller work does not seed it (tools/affected-tests.js, timingVerdict).
  REACH = affectedTests.reach(BASE, null, { timing: true });
  if (REACH.changed.length === 0) {
    console.log(`usage: nothing changed since ${BASE}, so no timing case is affected. Name what to measure from (--base main, --base <plugin>/vX.Y.Z) or use --scope all with a "# gate-all-ok: <reason>" comment.`);
    process.exit(2);
  }
  for (const v of REACH.verdicts) console.log(`  ${v.file}: timing: ${v.timing ? 'yes' : 'no'} (${v.reason})`);
  console.log(REACH.buildWide ? `scope: build-wide change (${REACH.buildWide}): every timing case runs`
    : `scope: timing reach of ${REACH.verdicts.filter((v) => v.timing).length} of ${REACH.changed.length} changed file(s) since ${BASE}`);
}
// ---- Stale and missing binaries ------------------------------------------------------------------------------------
// The test sources of each suite (a missing suite is reported only when one of its timing TUs is in scope).
const SUITE_DIRS = {
  dsp_core_tests: ['dsp/tests/unit/core/'], dsp_primitives_tests: ['dsp/tests/unit/primitives/'],
  dsp_processors_tests: ['dsp/tests/unit/processors/'], dsp_systems_tests: ['dsp/tests/unit/systems/'],
  dsp_effects_tests: ['dsp/tests/unit/effects/'], shared_tests: ['plugins/shared/tests/'],
  plugin_tests: ['plugins/iterum/tests/'], approval_tests: ['plugins/iterum/tests/approval/'],
  krate_demo_fixture_tests: ['apps/krate-demo/fixture-plugin/tests/'],
};
const suiteDirs = (t) => SUITE_DIRS[t] || [`plugins/${t.replace(/_tests$/, '')}/tests/`];
const inSuite = (t, f) => suiteDirs(t).some((d) => f.startsWith(d))
  && !(t === 'plugin_tests' && f.startsWith('plugins/iterum/tests/approval/'));
const TIMING_TU = NO_LONG ? /\[(?:performance|perf|\.perf|benchmark|!benchmark)\]/ : /\[(?:performance|perf|\.perf|benchmark|!benchmark|long)\]/;
const G = affectedTests.graph();
// Forward include edges, from the graph's includers (reverse) map.
const includes = new Map();
for (const [target, froms] of G.includers) for (const f of froms) { if (!includes.has(f)) includes.set(f, new Set()); includes.get(f).add(target); }
const mtimeOf = (f) => { try { return fs.statSync(path.join(affectedTests.ROOT, f)).mtimeMs; } catch { return 0; } };
// The newest source a set of TUs compiles: their include closure, plus the .cpp beside each header (a library TU).
function newestSource(tus) {
  const seen = new Set(tus);
  const queue = [...tus];
  while (queue.length) {
    const f = queue.pop();
    const next = [...(includes.get(f) || [])];
    if (/\.(h|hpp|hh)$/i.test(f)) for (const ext of ['.cpp', '.cc', '.cxx']) { const c = f.replace(/\.(h|hpp|hh)$/i, ext); if (G.text.has(c)) next.push(c); }
    for (const n of next) if (!seen.has(n)) { seen.add(n); queue.push(n); }
  }
  let best = { file: null, ms: 0 };
  for (const f of seen) { const ms = mtimeOf(f); if (ms > best.ms) best = { file: f, ms }; }
  return best;
}
// Timing TUs in a suite's test directories that are in scope (reached by the change, or all under --scope all).
const timingTusInScope = (t) => [...G.text].filter(([f, s]) => inSuite(t, f) && /\.(cpp|cc|cxx)$/i.test(f)
  && TIMING_TU.test(s) && (!REACH || REACH.buildWide || affectedTests.isAffected(REACH, f))).map(([f]) => f);
const stamp = (ms) => new Date(ms).toISOString().replace('T', ' ').slice(0, 16);
const problems = [];   // { t, kind: 'STALE' | 'NOT BUILT', detail }

// One input-file line (Catch2 test-spec syntax): '\' escapes, an unescaped ',' would split the name.
const specLine = (name) => `"${name.replace(/[\\",]/g, (c) => `\\${c}`)}"`;
const results = [];

// Synchronous cooldown between suites. Atomics.wait blocks this thread outright,
// which is what we want: nothing of ours should run during a settle, not even an
// event loop turn.
// 20 s was measured to be INSUFFICIENT on this hardware: with a 20 s settle the
// batched lane still produced a different failure set on every pass (aether_reverb,
// spectral_morph, seraphis -- none of them twice), while each suite passed when run
// alone. If you need a verdict you can rely on, run ONE suite per invocation with
// real idle time between them; batching is a convenience, not a gate.
const SETTLE_MS = Number(process.env.SETTLE_MS || 60000);
function settle(ms) {
  const buf = new Int32Array(new SharedArrayBuffer(4));
  Atomics.wait(buf, 0, 0, ms);
}

let first = true;
for (const t of targets) {
  const exe = path.join(BIN, `${t}.exe`);
  if (!fs.existsSync(exe)) {
    const reachedTus = timingTusInScope(t);
    if (reachedTus.length === 0) { console.log(`SKIP ${t} (not built; no timing TU in scope)`); continue; }
    const detail = `not built, but ${reachedTus.length} timing TU(s) in scope (${reachedTus.slice(0, 3).join(', ')}${reachedTus.length > 3 ? ', ...' : ''}): build ${t} first`;
    console.log(`NOT BUILT ${t}: ${detail}`);
    problems.push({ t, kind: 'NOT BUILT', detail });
    continue;
  }
  // Narrow the suite to the affected timing cases (a Catch2 -f name file), or skip it.
  let caseFile = '';
  let caseTus = null;   // the TUs of the selected cases (null: every timing TU of the suite)
  if (REACH && !REACH.buildWide) {
    const cases = affectedTests.listCases(exe, FILTER);
    if (cases) {
      const keep = cases.filter((c) => affectedTests.isAffected(REACH, c.file));
      if (keep.length === 0) { console.log(`SKIP ${t} (no timing case affected; ${cases.length} in the suite)`); continue; }
      caseFile = path.resolve('f:/tmp', `cpu_${t}.cases`);
      fs.writeFileSync(caseFile, [...new Set(keep.map((c) => specLine(c.name.trim())))].join('\n') + '\n');
      caseTus = [...new Set(keep.map((c) => c.file).filter(Boolean))];
      console.log(`scope: ${t}: ${keep.length} of ${cases.length} timing case(s) affected`);
    }
  }
  // Never time an executable older than a source its selected cases compile.
  const tus = caseTus && caseTus.length ? caseTus : [...G.text.keys()].filter((f) => inSuite(t, f) && /\.(cpp|cc|cxx)$/i.test(f) && TIMING_TU.test(G.text.get(f)));
  const exeMs = fs.statSync(exe).mtimeMs;
  const newest = newestSource(tus);
  if (newest.ms > exeMs) {
    const detail = `${exe} built ${stamp(exeMs)} is older than ${newest.file} (${stamp(newest.ms)}): rebuild ${t} first`;
    console.log(`STALE ${t}: ${detail}`);
    problems.push({ t, kind: 'STALE', detail });
    continue;
  }
  if (CHECK_ONLY) { console.log(`READY ${t} (built ${stamp(exeMs)}, newest source ${stamp(newest.ms)})`); continue; }
  if (!first && SETTLE_MS > 0) {
    process.stdout.write(`settle ${SETTLE_MS / 1000}s ... `);
    settle(SETTLE_MS);
  }
  first = false;
  process.stdout.write(`RUN  ${t} ... `);
  // Strictly sequential: spawnSync blocks, so no two suites are ever in flight.
  // On Windows the suite goes through the pinning helper (see CORE PLACEMENT).
  const opts = { encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 };
  const r = process.platform === 'win32'
    ? spawnSync('pwsh', ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass',
        '-File', path.join('tools', 'pin-perf-cores.ps1'), '-Exe', exe,
        ...(caseFile ? ['-InputFile', caseFile] : ['-ExeArgs', FILTER])], opts)
    : spawnSync(exe, caseFile ? ['-f', caseFile, '--order', 'decl'] : [FILTER], opts);
  const out = `${r.stdout || ''}${r.stderr || ''}`;
  const log = path.join('f:/tmp', `cpu_${t}.log`);
  try { fs.writeFileSync(log, out); } catch { /* log dir optional */ }
  const summary = out.trim().split(/\r?\n/).filter(Boolean).pop() || '(no output)';
  const ok = r.status === 0;
  console.log(`${ok ? 'PASS' : 'FAIL'}  ${summary}`);
  if (!ok) console.log(`      full output: ${log}`);
  results.push({ t, ok });
}

if (problems.length) {
  console.log(`\nNOT MEASURED: ${problems.length} suite(s) the change reaches have no current executable:`);
  for (const p of problems) console.log(`  ${p.kind} ${p.t}: ${p.detail}`);
  console.log(`Build them in this tree (${BIN}) and run again; a timing verdict on stale or missing executables is invalid.`);
}
if (CHECK_ONLY) process.exit(problems.length ? 1 : 0);
const failed = results.filter((r) => !r.ok);
console.log(`\n${results.length - failed.length}/${results.length} suites passed.`);
if (failed.length) {
  console.log(`FAILED: ${failed.map((r) => r.t).join(', ')}`);
  console.log('Before treating any of these as a defect: confirm nothing else was');
  console.log('running, then re-run that suite ALONE, after the machine has idled.');
  console.log('A suite that flips verdicts between runs is measuring the machine,');
  console.log('not the code -- raise SETTLE_MS. Never relax a budget to fit.');
  process.exit(1);
}
if (problems.length) process.exit(1);
