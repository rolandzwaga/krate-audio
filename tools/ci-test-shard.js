#!/usr/bin/env node
// CI test shard runner: runs one slice of the per-push (or nightly [long]) test lane.
//
// WHY: the per-push lane ran every test executable one after another inside the build job. That was 9 min
// when the repository had six plugins and 45+ min once the Vorago suites landed (2026-10-09, measured on a
// 32-core box; the GitHub runner is slower), against a 20-minute step cap. Each plugin added makes it worse.
// The build job now uploads the test binaries once and a matrix of shard jobs runs them in parallel; the time
// per shard stays flat as suites are added because a new suite is a new slice, not new minutes.
//
// HOW THE SLICES ARE CUT: every executable in the manifest is one unit, except the big suites, which are split
// with Catch2's own --shard-count / --shard-index (kSuiteShards below; no test edits, Catch2 partitions the
// filtered case list deterministically). Units are assigned to the N job shards by longest-processing-time-
// first over the measured seconds in tools/ci-test-times.json, so the slowest unit goes first and the shards
// end up roughly even. A stale timing entry only unbalances the shards; it never changes what runs.
// The nightly long lane deals single test cases instead (one unit per [long] case, weighted by long_cases in the
// same file), because its cases range from seconds to a quarter of an hour and a count-based slice cannot be balanced.
//
// WITHIN A PER-PUSH SHARD the executables still run one at a time: concurrent heavy DSP suites on a 4-vCPU / 7 GB
// runner caused memory-pressure segfaults (the reason the old lane was sequential). THE LONG LANE runs one process
// per case, as many at a time as the runner has cores: the runners have 16 GB now, its cases are single-threaded
// renders, and one at a time used a quarter of the machine (the lane hit its 180-min cap every night, 2026-11). The
// shard prints the least free memory it saw. A case over kLongCaseCapSeconds is stopped and named, so that one slow
// case no longer costs the results of the whole shard.
//
// Usage:
//   node tools/ci-test-shard.js --os <windows|macos|linux> --bin <dir> --manifest <file>
//                               --shard <i> --count <N> [--long true|false] [--list] [--dry-run]
//   --manifest  one executable basename per line (no extension), written by the build job from the same
//               change-detection selection the build used
//   --list      print the assignment of every shard and exit (no tests run; the long lane lists the binaries)
//   --long      run the nightly [long]~[vorago-sweep] lane instead of the per-push lane
//   --sanitize  ASan/UBSan binaries: the per-push lane minus [wallclock] (~21 min of tests at native speed, so
//               the usual 8 shards stay well inside their cap at the ~2-3x sanitizer slowdown)
//   --log-dir   also write everything this shard prints to <dir>/<os>-shard<i>.log (uploaded as an artifact)
//   --skip-presets  do not mirror the Windows factory-preset install (local runs: the build already did it)
//
// TIMES ARE ANNOTATED TOO: each shard posts its units' measured seconds as a `ci-test-times` notice, and warns once
// when an estimate is more than 2x off; node tools/refresh-ci-test-times.js --run <id> rewrites the times file.
//
// FAILURES ARE ANNOTATED: every failed Catch2 assertion becomes a ::error annotation (file, line, test case,
// expression and expansion) and the failed test-case names go into one ::notice. The annotations are readable
// through the check-runs API with a token that cannot download job logs, so a red shard names its failing
// tests without anyone opening the log.
'use strict';
const { spawn, spawnSync } = require('child_process');
const os = require('os');
const fs = require('fs');
const path = require('path');

// --- Catch2 console-reporter parsing ----------------------------------------------------------------------
// The console reporter prints, for each test case with a failure:
//   -------------------------------------------------------------------------------
//   <test case name>            (continuation lines unindented; section names indented by two spaces)
//   -------------------------------------------------------------------------------
//   <file>:<line>
//   ...............................................................................
//
//   <file>:<line>: FAILED:      (MSVC builds print <file>(<line>): FAILED:)
//     REQUIRE( expr )
//   with expansion:
//     1 == 2
// Returns [{ file, line, testCase, detail }] for every FAILED assertion in `text`.
function parseCatch2Failures(text) {
    const lines = text.split(/\r?\n/);
    const dash = /^-{40,}$/;
    const failed = /^(.+?)(?::(\d+)|\((\d+)\)): FAILED:$/;
    const out = [];
    let testCase = '(unknown test case)';
    for (let i = 0; i < lines.length; ++i) {
        if (dash.test(lines[i])) {
            // Header: dash line, name (plus indented section names), dash line. Skip to the closing dash so
            // it is not read as another opening one.
            let j = i + 1;
            const name = [];
            for (; j < lines.length && !dash.test(lines[j]); ++j) {
                if (lines[j] !== '' && !/^\s/.test(lines[j])) name.push(lines[j]);
            }
            if (j < lines.length && name.length > 0) { testCase = name.join(' '); i = j; }
            continue;
        }
        const m = failed.exec(lines[i]);
        if (!m) continue;
        const detail = [];
        // 24 lines: Catch2 wraps at 80 columns, and a block-rate message names its keys after ~7 lines
        for (let j = i + 1; j < lines.length && lines[j] !== '' && detail.length < 24; ++j) detail.push(lines[j].trim());
        out.push({ file: m[1], line: Number(m[2] || m[3]), testCase, detail: detail.join(' ') });
    }
    return out;
}
// Title of the per-shard timing annotation that tools/refresh-ci-test-times.js reads back.
const kTimesTitle = 'ci-test-times';
module.exports = { parseCatch2Failures, kTimesTitle };
if (require.main !== module) return;

const args = process.argv.slice(2);
const opt = (name, dflt) => { const i = args.indexOf(name); return i >= 0 && args[i + 1] !== undefined ? args[i + 1] : dflt; };
const flag = (name) => args.includes(name);

const osName = opt('--os', process.platform === 'win32' ? 'windows' : process.platform === 'darwin' ? 'macos' : 'linux');
const binDir = opt('--bin', 'build/bin/Release');
const manifestPath = opt('--manifest', 'build/test-manifest.txt');
const shardIndex = Number(opt('--shard', '0'));
const shardCount = Number(opt('--count', '8'));
const longLane = String(opt('--long', 'false')) === 'true';
// Sanitizer lane (sanitizers-nightly.yml via ci.yml `sanitize`): ASan + UBSan binaries, ~2-3x slower.
const sanitizeLane = String(opt('--sanitize', 'false')) === 'true';
const listOnly = flag('--list');
const dryRun = flag('--dry-run');
const logDir = opt('--log-dir', '');

// Everything printed goes to stdout and, with --log-dir, to the shard's log file as well.
let logFile = null;
if (logDir) {
    fs.mkdirSync(logDir, { recursive: true });
    logFile = fs.openSync(path.join(logDir, `${osName}-shard${shardIndex}.log`), 'w');
}
const emit = (s) => { process.stdout.write(s); if (logFile !== null) fs.writeSync(logFile, s); };
const log = (line) => emit(`${line}\n`);

// Per-push lane: the minimum number of Catch2 shards each executable is cut into. On top of that a suite is cut into
// ceil(measured seconds / kTargetUnitSeconds) slices, so a suite that grows gets more slices as soon as its time is
// refreshed (node tools/refresh-ci-test-times.js --run <id>), without an edit here. membrum_tests ran as one 1743 s
// unit beside ~300 s shards on run 46259731904 (2026-11-29) because its entry said 31 s and nothing cut it.
// (The long lane deals single test cases instead: see "cut the units".)
const kSuiteShards = { dsp_systems_tests: 6, vorago_tests: 2, seraphis_tests: 2 };
const kTargetUnitSeconds = 300;

// Per-push: everything except perf/benchmark and the [long] renders (those run nightly, and always locally).
// Nightly: ONLY the [long] renders, minus the Vorago factory sweep, which has its own sharded nightly job.
// Sanitizer: the per-push lane minus [wallclock], whose wall-clock bars cannot hold at the sanitizer slowdown.
const kFilter = longLane ? '[long]~[vorago-sweep]'
    : sanitizeLane ? '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[wallclock]'
    : '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]';
const kLongCaseCapSeconds = 5400;  // the long lane stops a case that runs longer; the job step is capped at 180 min
const kWarnSeconds = 900;  // a unit over this prints a ::warning:: - rebalance kSuiteShards, do not wait for red

if (!Number.isInteger(shardIndex) || !Number.isInteger(shardCount) || shardCount < 1 || shardIndex < 0 || shardIndex >= shardCount) {
    console.error(`ci-test-shard: bad --shard ${shardIndex} / --count ${shardCount}`);
    process.exit(2);
}

const timesFile = path.join(__dirname, 'ci-test-times.json');
const times = JSON.parse(fs.readFileSync(timesFile, 'utf8'));
const laneTimes = (longLane ? times.long : times.per_push) || {};

if (!fs.existsSync(manifestPath)) {
    log(`ci-test-shard: no manifest at ${manifestPath} - nothing to run`);
    process.exit(0);
}
const suites = fs.readFileSync(manifestPath, 'utf8').split(/\r?\n/).map((s) => s.trim()).filter(Boolean);
if (suites.length === 0) {
    log('ci-test-shard: empty manifest - nothing to run');
    process.exit(0);
}

// --- Catch2 listing and input files (same rules as tools/run-gate.js) -------------------------------------
const exeOf = (suite) => path.join(binDir, osName === 'windows' ? `${suite}.exe` : suite);
const LIST = ['--list-tests', '--verbosity', 'quiet', '--order', 'decl'];
// Quiet listing prints one name per line, a name starting with '#' in quotes (catch_reporter_helpers.cpp).
const parseList = (text) => text.split(/\r?\n/).filter((l) => l.trim() !== '').map((l) => (/^"#.*"$/.test(l) ? l.slice(1, -1) : l));
// One input-file line (catch_test_spec_parser.cpp): inside a quoted name '\' escapes the next character, an unescaped
// ',' makes the spec invalid and '"' ends the name.
const specLine = (name) => `"${name.replace(/[\\",]/g, (c) => `\\${c}`)}"`;
function listCases(suite, argv) {
    const r = spawnSync(exeOf(suite), [...argv, ...LIST], { encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 });
    return r.status === 0 ? parseList(r.stdout) : null;
}

// --- cut the units ---------------------------------------------------------------------------------------
// Per-push: whole suites and Catch2 --shard-index slices, weighted by tools/ci-test-times.json per_push.
// Long lane: one unit per [long] TEST CASE, weighted by its measured seconds (long_cases), so a shard's load is
// known case by case. Catch2's --shard-count splits by case COUNT, and the [long] cases range from 1 s to 15 min:
// a dsp_systems_tests eighth estimated at 33 min ran 2 h 46 min on CI and the lane never finished (2026-11-14).
const kUnknownCaseSeconds = 120;  // a [long] case with no measurement yet
const caseTimes = times.long_cases || {};
// [long] cases that no nightly job can finish: each renders 8 h of audio for three seeds in one go, hours of wall clock on
// a fast machine (vorago_engine_longrun_test.cpp). Shard 0 names them in a warning every night. To bring them back, give
// every seed a case of its own; until then they run in the local close lane only.
const kTooLongForLane = { dsp_systems_tests: ['VoragoEngine_OvernightSoak', 'VoragoEngine_OvernightEvolution'] };
const units = [];
for (const suite of suites) {
    if (longLane && fs.existsSync(exeOf(suite))) {
        const names = listCases(suite, [kFilter]);
        if (names === null) {
            log(`::warning::${suite}: listing its [long] cases failed - it runs whole`);
        } else if (names.some((n) => /^\s*\*|\*\s*$/.test(n))) {
            log(`::warning::${suite}: a case name starts or ends with '*' (a Catch2 wildcard) - it runs whole`);
        } else {
            // Catch2 matches names case-insensitively: cases sharing a name go to one shard, named once.
            const seen = new Set();
            for (const n of names) {
                const key = n.trim().toLowerCase();
                if (seen.has(key)) continue;
                seen.add(key);
                if ((kTooLongForLane[suite] || []).includes(n.trim())) {
                    if (shardIndex === 0) log(`::warning::NOT RUN in this lane, too long for any job: ${suite}: ${n.trim()} (kTooLongForLane in tools/ci-test-shard.js)`);
                    continue;
                }
                const t = (caseTimes[suite] || {})[n.trim()];
                units.push({ suite, name: n.trim(), est: t !== undefined ? t : kUnknownCaseSeconds });
            }
            continue;
        }
    }
    const total = laneTimes[suite] !== undefined ? laneTimes[suite] : 60;  // unknown suite: assume a minute
    const k = longLane ? 1 : Math.max(kSuiteShards[suite] || 1, Math.ceil(total / kTargetUnitSeconds));
    for (let idx = 0; idx < k; ++idx) {
        units.push({ suite, idx, k, est: total / k });
    }
}
// Longest-processing-time first onto the least-loaded shard. Deterministic: ties keep manifest order.
units.sort((a, b) => b.est - a.est || a.suite.localeCompare(b.suite)
    || (a.name || '').localeCompare(b.name || '') || (a.idx || 0) - (b.idx || 0));
const shards = Array.from({ length: shardCount }, () => ({ load: 0, units: [] }));
for (const u of units) {
    let best = 0;
    for (let s = 1; s < shardCount; ++s) { if (shards[s].load < shards[best].load) best = s; }
    shards[best].units.push(u);
    shards[best].load += u.est;
}

const labelOf = (u) => (u.name !== undefined ? `${u.suite}: ${u.name}` : u.k > 1 ? `${u.suite} [${u.idx + 1}/${u.k}]` : u.suite);
// "a_tests (3 cases), b_tests [1/2]": the units of one shard, its cases counted per suite
function summaryOf(shardUnits) {
    const counts = new Map();
    for (const u of shardUnits) if (u.name !== undefined) counts.set(u.suite, (counts.get(u.suite) || 0) + 1);
    return [...shardUnits.filter((u) => u.name === undefined).map(labelOf),
        ...[...counts].map(([suite, n]) => `${suite} (${n} case${n === 1 ? '' : 's'})`)].join(', ') || '(empty)';
}
if (listOnly) {
    log(`lane: ${longLane ? 'long' : 'per-push'}  filter: ${kFilter}  shards: ${shardCount}`);
    shards.forEach((s, i) => {
        log(`shard ${i}: est ${Math.round(s.load)} s  ${summaryOf(s.units)}`);
    });
    process.exit(0);
}

// --- Windows: mirror the POST_BUILD factory-preset install (cmake/KratePlugin.cmake) ----------------------
// krate_plugin_install_presets() copies plugins/<dir>/resources/presets[/<src>] into
// %PROGRAMDATA%\Krate Audio\<Target>[\<dest>] as a POST_BUILD step of the plugin target, and the preset tests
// read that tree back (Platform::getFactoryPresetDirectory). The test job never builds, so it copies the same
// trees from the checkout. Windows only, exactly like the cmake function.
function installWindowsPresets() {
    if (osName !== 'windows' || flag('--skip-presets')) return;
    const programData = process.env.PROGRAMDATA;
    if (!programData) { log('::warning::PROGRAMDATA is unset - factory presets not installed'); return; }
    const plugins = [
        ['iterum', 'Iterum'], ['disrumpo', 'Disrumpo'], ['ruinae', 'Ruinae'], ['innexus', 'Innexus'],
        ['gradus', 'Gradus'], ['membrum', 'Membrum', 'Kit Presets', 'Kits'], ['seraphis', 'Seraphis'], ['vorago', 'Vorago'],
        ['profundum', 'Profundum'],
    ];
    for (const [dir, target, srcSub, destSub] of plugins) {
        let src = path.join('plugins', dir, 'resources', 'presets');
        if (srcSub) src = path.join(src, srcSub);
        if (!fs.existsSync(src)) continue;
        let dest = path.join(programData, 'Krate Audio', target);
        if (destSub) dest = path.join(dest, destSub);
        try {
            fs.mkdirSync(dest, { recursive: true });
            fs.cpSync(src, dest, { recursive: true, force: true });
            log(`installed ${target} factory presets -> ${dest}`);
        } catch (e) {
            // A developer box may hold a protected ProgramData tree the build already filled; the CI runner
            // is elevated. Report and carry on: a missing tree fails the preset tests with a clear message.
            log(`::warning::could not install ${target} factory presets to ${dest}: ${e.message}`);
        }
    }
}

// --- run this shard --------------------------------------------------------------------------------------
const mine = shards[shardIndex].units;
log(`ci-test-shard: ${osName} shard ${shardIndex}/${shardCount}, ${longLane ? 'long' : 'per-push'} lane, filter ${kFilter}`);
log(`units (est ${Math.round(shards[shardIndex].load)} s): ${summaryOf(mine)}`);
if (mine.length === 0) process.exit(0);

installWindowsPresets();

// Returns the executable's output whole for the failure parse. live: also streams it as it arrives (a hung test still
// shows how far it got when the step timeout kills it); runs side by side would mix their lines.
function runExe(exe, argv, { live, capSeconds = 0 }) {
    return new Promise((resolve) => {
        const chunks = [];
        const child = spawn(exe, argv, { stdio: ['ignore', 'pipe', 'pipe'], timeout: capSeconds * 1000, killSignal: 'SIGKILL' });
        const onData = (d) => { const s = d.toString(); if (live) emit(s); chunks.push(s); };
        child.stdout.on('data', onData);
        child.stderr.on('data', onData);
        child.on('error', (e) => resolve({ rc: 127, error: e.message, out: chunks.join('') }));
        child.on('close', (code, signal) => resolve({ rc: code === null ? 128 : code, signal, out: chunks.join('') }));
    });
}

// Catch2 prints absolute __FILE__ paths; annotations want them relative to the checkout.
const cwd = process.cwd();
function repoRelative(file) {
    const norm = (p) => p.replace(/\\/g, '/');
    const f = norm(file), root = norm(cwd).replace(/\/$/, '') + '/';
    const same = process.platform === 'win32' ? f.toLowerCase().startsWith(root.toLowerCase()) : f.startsWith(root);
    return same ? f.slice(root.length) : f;
}
// GitHub keeps at most ten error annotations per step; the rest are in the log artifact and the ::notice.
const kMaxErrorAnnotations = 10;
const annotation = (s) => s.replace(/%/g, '%25').replace(/\r/g, '%0D').replace(/\n/g, '%0A');
const property = (s) => annotation(s).replace(/:/g, '%3A').replace(/,/g, '%2C');

(async () => {
    let failed = 0;
    let errorAnnotations = 0;
    const results = [];
    const failedCases = [];
    const workers = longLane ? os.cpus().length : 1;
    let leastFree = os.freemem();
    const memoryWatch = setInterval(() => { leastFree = Math.min(leastFree, os.freemem()); }, 1000);
    const runUnit = async (u) => {
        const exe = exeOf(u.suite);
        const label = labelOf(u);
        // --order decl: Catch2 >= 3.9 defaults to random order, which re-seeds every shard and breaks disjoint coverage.
        let argv;
        let caseFileError = '';
        if (u.name !== undefined) {
            // Exactly the dealt case, through an input file that must read back as the same case (a name Catch2
            // parses differently would otherwise drop out of the lane without a trace).
            const file = path.join(logDir || os.tmpdir(), `${osName}-shard${shardIndex}-${mine.indexOf(u)}.cases`);
            fs.writeFileSync(file, specLine(u.name) + '\n');
            argv = ['-f', file, '--skip-benchmarks', '--order', 'decl', '--durations', 'yes'];
            const back = listCases(u.suite, ['-f', file]);
            if (back === null || back.length !== 1) {
                caseFileError = `${label}: the case file named 1 case, Catch2 read back ${back === null ? 'an error' : back.length}`;
            }
        } else {
            // --durations yes: a green log names its cases too.
            argv = [kFilter, '--skip-benchmarks', '--order', 'decl', '--durations', 'yes'];
            // A whole suite with no [long] cases holds zero cases; so can a Catch2 slice of a small set.
            if (longLane || u.k > 1) argv.push('--allow-running-no-tests');
            if (u.k > 1) argv.push('--shard-count', String(u.k), '--shard-index', String(u.idx));
        }
        const live = workers === 1;
        const open = () => { log(`::group::${label}`); log(`$ ${exe} ${argv.join(' ')}`); };
        if (live) open(); else log(`start ${label}`);
        const t0 = Date.now();
        let rc = 0;
        let out = '';
        if (!fs.existsSync(exe)) {
            log(`::error::${exe} is not in the test artifact`);
            rc = 127;
        } else if (caseFileError) {
            log(`::error::${caseFileError}`);
            rc = 2;
        } else if (!dryRun) {
            const capSeconds = longLane ? kLongCaseCapSeconds : 0;
            const r = await runExe(exe, argv, { live, capSeconds });
            rc = r.rc;
            out = r.out;
            // From here to the end of the unit nothing waits, so the lines of two units never mix.
            if (!live) { open(); emit(out); }
            if (r.error) log(`::error::${label}: ${r.error}`);
            const capped = capSeconds > 0 && Date.now() - t0 >= capSeconds * 1000;
            if (r.signal) log(`::error::${label} was killed by ${r.signal}${capped ? `: over the ${capSeconds / 60}-minute cap, split the case` : ''}`);
        } else if (!live) open();
        const wall = (Date.now() - t0) / 1000;
        log('::endgroup::');
        results.push({ name: label, rc, wall, unit: u });
        if (rc !== 0) {
            failed += 1;
            log(`::error::FAILED ${label} (exit ${rc}, ${wall.toFixed(0)} s)`);
            for (const f of parseCatch2Failures(out)) {
                const name = u.name !== undefined ? label : `${u.suite}: ${f.testCase}`;
                if (!failedCases.includes(name)) failedCases.push(name);
                if (errorAnnotations < kMaxErrorAnnotations) {
                    errorAnnotations += 1;
                    log(`::error file=${property(repoRelative(f.file))},line=${f.line},title=${property(name)}::${annotation(f.detail)}`);
                }
            }
        }
        if (wall > kWarnSeconds) {
            log(u.name !== undefined
                ? `::warning::${label} took ${wall.toFixed(0)} s - a shard cannot end before its longest case: split it`
                : `::warning::${label} took ${wall.toFixed(0)} s - raise its entry in kSuiteShards (tools/ci-test-shard.js) and refresh tools/ci-test-times.json`);
        }
    };
    const queue = [...mine];  // longest first
    await Promise.all(Array.from({ length: workers }, async () => { while (queue.length > 0) await runUnit(queue.shift()); }));
    clearInterval(memoryWatch);

    log('--- shard summary ---');
    for (const r of results) log(`${r.rc === 0 ? 'ok  ' : 'FAIL'} ${r.wall.toFixed(0).padStart(6)} s  ${r.name}`);
    log(`total ${results.reduce((a, r) => a + r.wall, 0).toFixed(0)} s in ${workers} worker(s), ${failed} failed, least free memory ${(leastFree / 2 ** 30).toFixed(1)} GB`);
    if (failedCases.length > 0) {
        log(`::notice title=${failedCases.length} failed test case(s) on ${osName} shard ${shardIndex}::${annotation(failedCases.join('\n'))}`);
    }
    // Measured seconds per unit, as an annotation: readable through the check-runs API with a token that cannot
    // download logs or artifacts. tools/refresh-ci-test-times.js --run <id> rewrites ci-test-times.json from them.
    if (!dryRun) {
        const lane = longLane ? 'long' : sanitizeLane ? 'sanitize' : 'per-push';
        // Passing suite/slice units only: a crash cuts a run short.
        const units = results.filter((r) => r.unit.name === undefined && r.rc === 0).map((r) => ({
            suite: r.unit.suite, idx: r.unit.idx || 0, k: r.unit.k || 1, wall: Math.round(r.wall), est: Math.round(r.unit.est),
        }));
        // Long-lane cases, red ones included: a red render has run to its end too.
        const cases = {};
        for (const r of results) if (r.unit.name !== undefined) (cases[r.unit.suite] = cases[r.unit.suite] || {})[r.unit.name] = Math.ceil(r.wall);
        log(`::notice title=${kTimesTitle}::${annotation(JSON.stringify({ os: osName, lane, shard: shardIndex, count: shardCount, units, cases }))}`);
        // Estimates more than 2x and two minutes off unbalance the shards: say so once, with the fix.
        const stale = units.filter((x) => Math.abs(x.wall - x.est) > Math.max(120, x.est));
        if (stale.length > 0) {
            log(`::warning::stale tools/ci-test-times.json (measured vs estimated s): ${stale.map((x) => `${x.suite}${x.k > 1 ? ` [${x.idx + 1}/${x.k}]` : ''} ${x.wall} vs ${x.est}`).join(', ')} - run node tools/refresh-ci-test-times.js --run ${process.env.GITHUB_RUN_ID || '<run id>'} and commit the result`);
        }
    }
    if (logFile !== null) fs.closeSync(logFile);
    // Leave only when the last lines are out: on a pipe stdout is asynchronous, and a bare process.exit() cut the
    // summary and the times annotation off in 11 of 20 shards (nightly trial of 2027-01-02).
    process.stdout.write('', () => process.exit(failed === 0 ? 0 : 1));
})();
