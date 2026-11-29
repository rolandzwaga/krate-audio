#!/usr/bin/env node
// ==============================================================================
// pre-pr-check.js  —  everything CI will reject, checked locally before a PR or a push
// ==============================================================================
// WHY: a PR went up from a branch whose Windows build had compiler warnings; CI's Windows leg ran ~1 h, then
// tools/check-build-warnings.js failed it (2026-11-29). A local incremental build prints a warning only while it
// compiles that file, so warnings from an earlier build stay invisible. This script makes them visible again and
// runs the rest of what CI judges, in one pass, one heavy job at a time:
//
//   1. lints      tools/hooks/guard-ci-gates.js --branch <base> (generators, every CI lint, workflow suites)
//   2. windows    touch every C/C++ file the branch changed, build CI's target set (read from ci.yml) with the
//                 log captured, then tools/check-build-warnings.js on it (CI does exactly this)
//   3. bundles    tools/check-bundle.js + the SDK validator on each plugin bundle built (CI does this)
//   4. tests      tools/run-gate.js --base <ref> over the built test executables (affected cases only)
//   5. tidy       tools/run-clang-tidy.ps1 -Base <ref> per changed area; any warning or error is red
//   6. linux      the same targets in WSL (~/lin-verify, GCC), log checked the same way
//
// It refuses a dirty tracked tree (a PR carries commits, not the working tree). Every run writes
// <git-dir>/krate-pre-pr.json {head, base, verdict, steps}; tools/hooks/guard-pre-pr.js blocks `git push` and
// `gh pr create` unless that record is green for HEAD. After a green run, the next run on a descendant of that
// HEAD (same base) only re-touches and re-tests what changed since then; --full starts over from the base.
//
// Building a plugin target installs it into the VST3 folder, so --plan lists the plugins the user must unload, and a
// run that builds any refuses to start without --unloaded (passed only after the user confirmed it).
//
// Usage:
//   node tools/pre-pr-check.js --plan [--base <ref>] [--full]   # what it would check, build and install
//   node tools/pre-pr-check.js [--unloaded] [--base <ref>] [--full]   # run it (long: run in the background)
//   node tools/pre-pr-check.js --self-test
//   --base  what the PR is measured against (default: merge-base of HEAD and origin/main)
// Exit codes: 0 = green, 1 = red, 2 = usage / precondition.
// ==============================================================================
'use strict';

const { execFileSync, spawnSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');
const CMAKE = process.platform === 'win32' ? 'C:/Program Files/CMake/bin/cmake.exe' : 'cmake';
const BUILD_DIR = 'build/windows-x64-release';
const TIDY_BUILD_DIR = 'build/windows-ninja';
const LINUX_TREE = '~/lin-verify';
const RECORD = 'krate-pre-pr.json';
const TEST_FILTER = '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]';
const CXX = /\.(c|cc|cpp|cxx|h|hh|hpp|hxx|inl|ipp)$/i;

// ------------------------------------------------------------------------------------------------------------------
// What CI builds, read from .github/workflows/ci.yml so the two cannot drift
// ------------------------------------------------------------------------------------------------------------------

const globToRegex = (g) =>
    new RegExp(`^${g.replace(/[.+?^${}()|[\]\\]/g, '\\$&').replace(/\*\*/g, '\0').replace(/\*/g, '[^/]*').replace(/\0/g, '.*')}$`);

/// { filters: {area: [RegExp]}, plugins: [{key, target, extras[]}], dspTests: [], sharedTests: [] } from ci.yml.
function readCi(text) {
    const lines = text.split(/\r?\n/);
    const filters = {};
    const at = lines.findIndex((l) => /^\s*filters:\s*\|\s*$/.test(l));
    if (at >= 0) {
        const indent = lines[at].search(/\S/);
        let area = null;
        for (let i = at + 1; i < lines.length; ++i) {
            const l = lines[i];
            if (!l.trim()) continue;
            if (l.search(/\S/) <= indent) break;
            const a = /^\s*([a-z]+):\s*$/.exec(l);
            const g = /^\s*-\s*'([^']+)'/.exec(l);
            if (a) filters[(area = a[1])] = [];
            else if (g && area) filters[area].push(globToRegex(g[1]));
        }
    }
    const plugins = [];
    const seen = new Set();
    for (const m of text.matchAll(/"([a-z]+):([A-Z][A-Za-z0-9]*):([a-z0-9_ ]*)"/g)) {
        if (seen.has(m[1])) continue;
        seen.add(m[1]);
        plugins.push({ key: m[1], target: m[2], extras: m[3].split(/\s+/).filter(Boolean) });
    }
    const dsp = /TARGETS="\$TARGETS (dsp_[a-z0-9_ ]+)"/.exec(text);
    const shared = /TARGETS="\$TARGETS (shared_[a-z0-9_ ]+)"/.exec(text);
    return {
        filters,
        plugins,
        dspTests: dsp ? dsp[1].trim().split(/\s+/) : [],
        sharedTests: shared ? shared[1].trim().split(/\s+/) : [],
    };
}

/// CI's selection for the changed paths: { areas, targets, tests, bundles }.
function planFor(changed, ci) {
    const hit = (area) => (ci.filters[area] || []).some((re) => changed.some((p) => re.test(p)));
    const areas = Object.keys(ci.filters).filter(hit);
    const on = (a) => areas.includes(a);
    const wide = on('dsp') || on('shared') || on('infra');
    const targets = [];
    if (on('dsp') || on('infra')) targets.push(...ci.dspTests);
    if (on('shared') || on('infra')) targets.push(...ci.sharedTests);
    const bundles = [];
    for (const p of ci.plugins) {
        if (!(wide || on(p.key))) continue;
        targets.push(p.target, ...p.extras);
        bundles.push(p.target);
    }
    if (targets.length && !targets.includes('validator')) targets.push('validator');
    return { areas, targets, tests: targets.filter((t) => t.endsWith('_tests')), bundles };
}

/// The changed paths whose mtime decides what MSBuild / Ninja recompile.
function touchable(paths) {
    return paths.filter((p) => CXX.test(p));
}

/// clang-tidy targets (run-clang-tidy.ps1 -Target) for the changed C/C++ files.
function tidyAreas(paths, ci) {
    const areas = new Set();
    for (const p of touchable(paths)) {
        if (p.startsWith('dsp/')) areas.add('dsp');
        else if (p.startsWith('plugins/shared/')) areas.add('shared');
        else {
            const m = /^plugins\/([^/]+)\//.exec(p);
            if (m && ci.plugins.some((pl) => pl.key === m[1])) areas.add(m[1]);
        }
    }
    return [...areas];
}

/// The repo C/C++ files named by check-build-warnings.js output (`::error file=<path>,line=<n>::...`), so the next
/// run recompiles them and the warning (if still there) is printed again. null when a warning cannot be pinned on
/// such a file (a linker warning, a header outside the repo): the next run then recompiles the whole branch.
function warnedFiles(checkerOutput, root) {
    const posixRoot = root.replace(/\\/g, '/').replace(/\/$/, '');
    const prefixes = [posixRoot, `/mnt/${posixRoot[0].toLowerCase()}${posixRoot.slice(2)}`].map((p) => `${p.toLowerCase()}/`);
    const files = new Set();
    for (const line of lines(checkerOutput)) {
        const m = /^::error(?: file=(.+?)(?:,line=\d+)?)?::/.exec(line);
        if (!m) continue;
        if (!m[1]) return null;
        let f = m[1].replace(/\\/g, '/');
        const hit = prefixes.find((p) => f.toLowerCase().startsWith(p));
        if (hit) f = f.slice(hit.length);
        if (/^([a-z]:)?\//i.test(f) || !CXX.test(f) || !fs.existsSync(path.join(root, f))) return null;
        files.add(f);
    }
    return [...files];
}

/// Why the run must not start, or null. A plugin target installs its bundle into the VST3 folder; a host that still
/// has the plugin loaded locks the DLL and the copy fails half-way with Resources/ already deleted (a white 200 px
/// editor). So a run that builds plugins needs --unloaded, passed only after the user confirmed they are unloaded.
function installRefusal(plan, unloaded) {
    if (unloaded || !plan.bundles.length) return null;
    return `REFUSED: this run builds and installs ${plan.bundles.join(', ')}. Ask the user to unload them (remove them ` +
        'from every host, or close the host), and after they confirm, run again with --unloaded.';
}

// ------------------------------------------------------------------------------------------------------------------
// Self-test
// ------------------------------------------------------------------------------------------------------------------

function selfTest() {
    const ci = readCi(fs.readFileSync(path.join(ROOT, '.github', 'workflows', 'ci.yml'), 'utf8'));
    let failed = 0;
    const check = (name, got, want) => {
        const g = JSON.stringify(got);
        const w = JSON.stringify(want);
        if (g !== w) {
            ++failed;
            console.log(`self-test FAIL: ${name}\n  want ${w}\n  got  ${g}`);
        }
    };
    const allPlugins = ci.plugins.flatMap((p) => [p.target, ...p.extras]);

    check('ci.yml: nine plugins', ci.plugins.map((p) => p.key),
        ['iterum', 'disrumpo', 'ruinae', 'innexus', 'gradus', 'membrum', 'seraphis', 'vorago', 'profundum']);
    check('ci.yml: dsp test exes', ci.dspTests,
        ['dsp_core_tests', 'dsp_primitives_tests', 'dsp_processors_tests', 'dsp_systems_tests', 'dsp_effects_tests', 'dsp_ieee_tests']);
    check('ci.yml: shared test exe', ci.sharedTests, ['shared_tests']);
    check('ci.yml: filter areas', Object.keys(ci.filters),
        ['dsp', 'shared', 'iterum', 'disrumpo', 'ruinae', 'innexus', 'gradus', 'membrum', 'seraphis', 'vorago', 'profundum', 'infra']);

    check('one plugin', planFor(['plugins/gradus/src/ui/x.h'], ci),
        { areas: ['gradus'], targets: ['Gradus', 'gradus_tests', 'validator'], tests: ['gradus_tests'], bundles: ['Gradus'] });
    check('iterum extras keep the validator once', planFor(['plugins/iterum/src/a.cpp'], ci).targets,
        ['Iterum', 'plugin_tests', 'approval_tests', 'validator']);
    check('docs only', planFor(['README.md', 'specs/x/plan.md', '.github/workflows/site.yml'], ci),
        { areas: [], targets: [], tests: [], bundles: [] });
    check('dsp: dsp exes + every plugin, no shared_tests', planFor(['dsp/include/krate/dsp/core/a.h'], ci).targets,
        [...ci.dspTests, ...allPlugins]);
    check('shared: shared_tests + every plugin', planFor(['plugins/shared/src/ui/a.h'], ci).targets,
        [...ci.sharedTests, ...allPlugins]);
    check('infra (CMakeLists.txt): everything', planFor(['CMakeLists.txt'], ci).targets,
        [...ci.dspTests, ...ci.sharedTests, ...allPlugins]);
    check('infra (ci.yml): everything', planFor(['.github/workflows/ci.yml'], ci).tests.length,
        ci.dspTests.length + ci.sharedTests.length + 10);

    check('touchable', touchable(['a.cpp', 'b.h', 'c.md', 'd.uidesc', 'e.HPP', 'CMakeLists.txt', 'f.inl']),
        ['a.cpp', 'b.h', 'e.HPP', 'f.inl']);
    check('tidy areas', tidyAreas(['dsp/x.cpp', 'plugins/shared/y.h', 'plugins/gradus/tests/z.cpp',
        'plugins/ruinae/docs/a.md', 'tests/q.cpp', 'tools/membrum-fit/a.cpp'], ci), ['dsp', 'shared', 'gradus']);

    const rel = 'plugins/shared/src/ui/arp_lane_header.h';
    const linuxRoot = `/mnt/${ROOT[0].toLowerCase()}${ROOT.slice(2).replace(/\\/g, '/')}`;
    const gradus = planFor(['plugins/gradus/src/ui/x.h'], ci);
    const testsOnly = planFor(['dsp/include/krate/dsp/core/a.h'], { ...ci, plugins: [] });
    check('installs without --unloaded -> refused', installRefusal(gradus, false) !== null, true);
    check('refusal names the plugin', /Gradus/.test(installRefusal(gradus, false) || ''), true);
    check('installs with --unloaded -> runs', installRefusal(gradus, true), null);
    check('no plugin built -> runs', installRefusal(testsOnly, false), null);
    check('nothing built -> runs', installRefusal(planFor(['README.md'], ci), false), null);
    check('warned: none',warnedFiles('check-build-warnings: OK (no warnings in a.log)\n', ROOT), []);
    check('warned: windows relative + linux absolute, deduplicated', warnedFiles([
        `::error file=${rel},line=12::${rel}:12: warning C4244: '=': conversion  (windows-build.log:40)`,
        `::error file=${linuxRoot}/${rel},line=12::${linuxRoot}/${rel}:12: warning unused [-Wunused]  (linux-build.log:9)`,
        'check-build-warnings: FAILED, 2 distinct warning(s).',
    ].join('\n'), ROOT), [rel]);
    check('warned: linker warning -> null', warnedFiles('::error::warning LNK4098: defaultlib  (w.log:3)\n', ROOT), null);
    check('warned: header outside the repo -> null',
        warnedFiles('::error file=C:/Program Files/x/y.h,line=3::...\n', ROOT), null);

    console.log(failed ? `pre-pr-check self-test: ${failed} FAILED` : 'pre-pr-check self-test: all cases OK');
    process.exit(failed ? 1 : 0);
}

// ------------------------------------------------------------------------------------------------------------------
// The run
// ------------------------------------------------------------------------------------------------------------------

function git(args) {
    return execFileSync('git', args, { cwd: ROOT, maxBuffer: 64 << 20, stdio: ['ignore', 'pipe', 'pipe'] }).toString().trim();
}
function lines(s) {
    return s.split(/\r?\n/).filter(Boolean);
}
const mmss = (ms) => `${Math.floor(ms / 60000)}m${String(Math.round((ms % 60000) / 1000)).padStart(2, '0')}s`;
const short = (sha) => String(sha).slice(0, 8);

function parseArgs(argv) {
    const o = { plan: false, full: false, unloaded: false, base: null };
    for (let i = 0; i < argv.length; ++i) {
        const a = argv[i];
        if (a === '--plan') o.plan = true;
        else if (a === '--full') o.full = true;
        else if (a === '--unloaded') o.unloaded = true;
        else if (a === '--base' && argv[i + 1]) o.base = argv[++i];
        else {
            console.log(`usage: unknown argument ${a} (node tools/pre-pr-check.js [--plan] [--unloaded] [--base <ref>] [--full])`);
            process.exit(2);
        }
    }
    return o;
}

/// True when a is b or an ancestor of b.
function isAncestor(a, b) {
    if (!a) return false;
    try {
        execFileSync('git', ['merge-base', '--is-ancestor', a, b], { cwd: ROOT, stdio: 'ignore' });
        return true;
    } catch {
        return false;
    }
}

/// Runs cmd with stdout + stderr into logFile. Returns the exit status (-1 when it could not start).
function runLogged(cmd, args, logFile) {
    const fd = fs.openSync(logFile, 'w');
    const r = spawnSync(cmd, args, { cwd: ROOT, stdio: ['ignore', fd, fd], windowsHide: true });
    fs.closeSync(fd);
    if (r.error) fs.appendFileSync(logFile, `\n[pre-pr-check] could not run ${cmd}: ${r.error.message}\n`);
    return r.error ? -1 : r.status;
}

const readLog = (f) => { try { return fs.readFileSync(f, 'utf8'); } catch { return ''; } };
const tail = (f, n) => lines(readLog(f)).slice(-n).join('\n');
const errorLines = (f, n) => {
    const errs = lines(readLog(f)).filter((l) => /\berror\b|FAILED:|fatal/i.test(l));
    return (errs.length ? errs.slice(0, n) : lines(readLog(f)).slice(-n)).join('\n');
};

function main() {
    const o = parseArgs(process.argv.slice(2));
    const ci = readCi(fs.readFileSync(path.join(ROOT, '.github', 'workflows', 'ci.yml'), 'utf8'));
    let head, base, branch;
    try {
        head = git(['rev-parse', 'HEAD']);
        branch = git(['rev-parse', '--abbrev-ref', 'HEAD']);
        base = git(['rev-parse', o.base || git(['merge-base', 'HEAD', 'origin/main'])]);
    } catch (err) {
        console.log(`cannot resolve HEAD / the base (${o.base || 'merge-base with origin/main'}): ${err.message}`);
        process.exit(2);
    }
    const recordFile = path.resolve(ROOT, git(['rev-parse', '--git-path', RECORD]));
    let prev = null;
    try { prev = JSON.parse(fs.readFileSync(recordFile, 'utf8')); } catch { /* none yet */ }

    if (!o.full && !o.plan && prev && prev.verdict === 'green' && prev.head === head && prev.base === base) {
        console.log(`PRE-PR GREEN already: ${short(head)} passed on ${prev.when} (--full runs it again)`);
        process.exit(0);
    }

    // What earlier runs on this branch already proved. A step resumes from the commit it last went green on; a build
    // leg from the commit it last compiled completely, plus the files that warned then. --full or a new base: none.
    const carry = !o.full && prev && prev.base === base && isAncestor(prev.head, head) ? prev : {};
    const verified = { tests: null, tidy: null, ...(carry.verified || {}) };
    const legs = { windows: null, linux: null, ...(carry.legs || {}) };

    const branchPaths = lines(git(['diff', '--name-only', `${base}...HEAD`]));
    const changedSince = (sha) => (sha === base ? branchPaths : lines(git(['diff', '--name-only', `${sha}..HEAD`])));
    const sinceOf = (sha) => (isAncestor(sha, head) ? sha : base);
    const legTouch = (leg) => (leg && leg.complete && Array.isArray(leg.warned) && isAncestor(leg.head, head)
        ? { from: leg.head, files: [...touchable(changedSince(leg.head)), ...leg.warned] }
        : { from: base, files: touchable(branchPaths) });

    const plan = planFor(branchPaths, ci);
    const touchW = legTouch(legs.windows);
    const touchL = legTouch(legs.linux);
    const touch = [...new Set([...touchW.files, ...touchL.files])].filter((p) => fs.existsSync(path.join(ROOT, p)));
    const testsSince = sinceOf(verified.tests);
    const tidySince = sinceOf(verified.tidy);
    const tidy = tidySince === head ? [] : tidyAreas(changedSince(tidySince), ci);
    const runTests = plan.tests.length > 0 && testsSince !== head;
    const from = (sha) => (sha === base ? 'the base' : short(sha));

    console.log('pre-PR check');
    console.log(`  HEAD      ${short(head)} (${branch})`);
    console.log(`  base      ${short(base)} (${o.base ? `--base ${o.base}` : 'merge-base with origin/main'})`);
    console.log(`  changed   ${branchPaths.length} paths on the branch`);
    console.log(`  CI areas  ${plan.areas.join(', ') || 'none (CI builds nothing)'}`);
    console.log(`  targets   ${plan.targets.join(' ') || 'none'}`);
    console.log(`  recompile ${touch.length} C/C++ files (windows since ${from(touchW.from)}, linux since ${from(touchL.from)})`);
    console.log(`  tests     ${runTests ? `${plan.tests.join(' ')} (cases affected since ${from(testsSince)})` : 'none'}`);
    console.log(`  tidy      ${tidy.length ? `${tidy.join(', ')} (files changed since ${from(tidySince)})` : 'none'}`);
    console.log(`  linux     ${plan.targets.length ? `the same targets in ${LINUX_TREE} (WSL), after the Windows build` : 'none'}`);
    console.log(`  installs  ${plan.bundles.join(', ') || 'none'}${plan.bundles.length ? '  <- the user must unload these plugins first' : ''}`);
    if (o.plan) process.exit(0);

    const refusal = installRefusal(plan, o.unloaded);
    if (refusal) {
        console.log(`\n${refusal}`);
        process.exit(2);
    }

    if (git(['status', '--porcelain', '--untracked-files=no'])) {
        console.log('\nREFUSED: tracked files have uncommitted changes. A PR carries commits; commit (or stash) first.');
        process.exit(2);
    }

    const outBase = fs.existsSync('F:/tmp') ? 'F:/tmp' : os.tmpdir();
    const out = path.join(outBase, 'pre-pr', new Date().toISOString().replace(/[:.]/g, '-'));
    fs.mkdirSync(out, { recursive: true });
    console.log(`  logs      ${out}\n`);

    const steps = [];
    const step = (name, fn) => {
        console.log(`> ${name} ...`);
        const t0 = Date.now();
        const r = fn() || { status: 'green' };
        r.name = name;
        r.ms = Date.now() - t0;
        steps.push(r);
        console.log(`  ${r.status.toUpperCase()} ${name} (${mmss(r.ms)})${r.detail ? `\n${r.detail.replace(/^/gm, '    ')}` : ''}`);
        return r;
    };
    const skip = (name, why) => step(name, () => ({ status: 'skipped', detail: why }));

    /// Builds the targets on one leg, then checks its log as CI does; returns the leg's new record entry.
    const buildLeg = (leg, run) => {
        const log = path.join(out, `${leg}-build.log`);
        const b = step(`${leg} build`, () => {
            const s = run(log);
            return s === 0 ? { status: 'green', log } : { status: 'red', log, detail: errorLines(log, 20) };
        });
        const wlog = path.join(out, `${leg}-warnings.log`);
        step(`${leg} warnings`, () => {
            const s = runLogged(process.execPath, ['tools/check-build-warnings.js', log], wlog);
            return s === 0 ? { status: 'green', log: wlog } : { status: 'red', log: wlog, detail: lines(readLog(wlog)).slice(0, 30).join('\n') };
        });
        return { head, complete: b.status === 'green', warned: warnedFiles(readLog(wlog), ROOT) };
    };

    // 1. The commit gate over the whole branch (cheap, always in full).
    step('lints', () => {
        const log = path.join(out, 'lints.log');
        const s = runLogged(process.execPath, ['tools/hooks/guard-ci-gates.js', '--branch', base], log);
        return s === 0 ? { status: 'green', log } : { status: 'red', log, detail: tail(log, 40) };
    });

    // 2. Make the changed files recompile, so their warnings are printed in THIS build's log.
    const now = new Date();
    for (const p of touch) fs.utimesSync(path.join(ROOT, p), now, now);

    let windowsBuilt = false;
    if (!plan.targets.length) {
        skip('windows build', 'CI builds nothing for these paths');
        legs.windows = { head, complete: true, warned: [] };
    } else if (!fs.existsSync(path.join(ROOT, BUILD_DIR, 'CMakeCache.txt'))) {
        step('windows build', () => ({ status: 'red', detail: `${BUILD_DIR} is not configured: "${CMAKE}" --preset windows-x64-release` }));
        legs.windows = null;
    } else {
        legs.windows = buildLeg('windows', (log) => runLogged(CMAKE, ['--build', BUILD_DIR, '--config', 'Release',
            '--target', ...plan.targets, '--', '-m:2', '-nr:false', '-v:minimal'], log));
        windowsBuilt = legs.windows.complete;
    }

    // 3. What CI's "Validate + resource-check built bundles" step runs.
    if (!windowsBuilt || !plan.bundles.length) {
        skip('bundles', plan.bundles.length ? 'needs a green Windows build' : 'no plugin built');
    } else {
        step('bundles', () => {
            const bundles = plan.bundles.map((b) => `${BUILD_DIR}/VST3/Release/${b}.vst3`);
            const log = path.join(out, 'bundles.log');
            const failures = [];
            if (runLogged(process.execPath, ['tools/check-bundle.js', ...bundles], log) !== 0) failures.push(`check-bundle.js (${log})`);
            const validator = path.join(ROOT, BUILD_DIR, 'bin', 'Release', process.platform === 'win32' ? 'validator.exe' : 'validator');
            for (const b of bundles) {
                const vlog = path.join(out, `validator-${path.basename(b, '.vst3')}.log`);
                if (runLogged(validator, ['-e', b], vlog) !== 0) failures.push(`validator ${path.basename(b)} (${vlog})`);
            }
            return failures.length ? { status: 'red', log, detail: failures.join('\n') } : { status: 'green', log };
        });
    }

    // 4. The test cases the change reaches (CI's per-push filter: no timing, no [long], no hidden cases).
    if (!plan.tests.length) {
        skip('tests', 'no test executable selected');
        verified.tests = head;
    } else if (!runTests) {
        skip('tests', `green on ${short(head)} already`);
    } else if (!windowsBuilt) {
        skip('tests', 'needs a green Windows build');
    } else {
        const t = step('tests', () => {
            const log = path.join(out, 'tests.log');
            const s = runLogged(process.execPath, ['tools/run-gate.js', '--base', testsSince, '--share', '4',
                '--filter', TEST_FILTER, ...plan.tests], log);
            const verdict = lines(readLog(log)).filter((l) => l.startsWith('GATE ')).pop() || tail(log, 5);
            return s === 0 ? { status: 'green', log, detail: verdict } : { status: 'red', log, detail: tail(log, 25) };
        });
        if (t.status === 'green') verified.tests = head;
    }

    // 5. clang-tidy on the changed files; CLAUDE.md: zero tidy warnings too.
    if (!tidy.length) {
        skip('clang-tidy', tidySince === head ? `green on ${short(head)} already` : 'no C/C++ change in dsp/ or a plugin');
        verified.tidy = head;
    } else if (process.platform !== 'win32') {
        skip('clang-tidy', 'run tools/run-clang-tidy.sh --base <ref> by hand on this OS');
    } else if (!fs.existsSync(path.join(ROOT, TIDY_BUILD_DIR, 'compile_commands.json'))) {
        step('clang-tidy', () => ({ status: 'red', detail: `${TIDY_BUILD_DIR}/compile_commands.json missing (clang-tidy-setup skill)` }));
    } else {
        const t = step('clang-tidy', () => {
            const bad = [];
            for (const area of tidy) {
                const log = path.join(out, `tidy-${area}.log`);
                const s = runLogged('pwsh', ['-NoProfile', '-File', 'tools/run-clang-tidy.ps1', '-Target', area,
                    '-BuildDir', TIDY_BUILD_DIR, '-Jobs', '4', '-Base', tidySince], log);
                const text = readLog(log);
                const warnings = Number((/Warnings:\s*(\d+)/.exec(text) || [])[1] || 0);
                const errors = Number((/Errors:\s*(\d+)/.exec(text) || [])[1] || 0);
                const unanalysed = lines(text).filter((l) => /Skipping \(not in compile_commands\.json\)/.test(l));
                if (s !== 0 || warnings || errors) bad.push(`${area}: exit ${s}, ${errors} errors, ${warnings} warnings (${log})`);
                if (unanalysed.length) bad.push(`${area}: not analysed, regenerate ${TIDY_BUILD_DIR}: ${unanalysed.join('; ')}`);
            }
            return bad.length ? { status: 'red', detail: bad.join('\n') } : { status: 'green' };
        });
        if (t.status === 'green') verified.tidy = head;
    }

    // 6. GCC: the Linux CI leg. After the Windows build, never beside it.
    if (!plan.targets.length) {
        skip('linux build', 'CI builds nothing for these paths');
        legs.linux = { head, complete: true, warned: [] };
    } else {
        const shell = `cmake --build ${LINUX_TREE} --parallel 4 --target ${plan.targets.join(' ')} 2>&1`;
        legs.linux = buildLeg('linux', (log) => (process.platform === 'win32'
            ? runLogged('wsl', ['-e', 'bash', '-lc', shell], log)
            : runLogged('bash', ['-lc', shell], log)));
    }

    const failed = steps.filter((s) => s.status === 'red').map((s) => s.name);
    const verdict = failed.length ? 'red' : 'green';
    fs.writeFileSync(recordFile, JSON.stringify({
        head, base, branch, verdict, failed, when: new Date().toISOString(), logs: out, verified, legs,
        steps: steps.map(({ name, status, ms, log }) => ({ name, status, seconds: Math.round(ms / 1000), log })),
    }, null, 2));

    console.log('\nsummary');
    for (const s of steps) console.log(`  ${s.status.padEnd(7)} ${s.name.padEnd(17)} ${mmss(s.ms)}`);
    console.log(verdict === 'green'
        ? `PRE-PR GREEN ${short(head)}: git push / gh pr create is unblocked for this commit`
        : `PRE-PR RED ${short(head)}: ${failed.join(', ')} (logs: ${out}). Fix, commit, run again: it resumes.`);
    process.exit(verdict === 'green' ? 0 : 1);
}

if (process.argv[2] === '--self-test') selfTest();
else main();
