#!/usr/bin/env node
// ==============================================================================
// pre-pr-check.js  —  the compiler warnings CI will reject, found locally before a PR
// ==============================================================================
// WHY: a PR went up from a branch whose Windows build had compiler warnings; CI's Windows leg ran ~1 h, then
// tools/check-build-warnings.js failed it (2026-11-29). A local incremental build prints a warning only while it
// compiles that file, so warnings from an earlier build stay invisible. Forcing recompiles to see them again cost
// ~20 min on Windows and ~50 on Linux per run (2026-11-30), so this script keeps a WARNING LEDGER per build tree
// instead and only builds incrementally:
//
//   1. lints      tools/hooks/guard-ci-gates.js --branch <base> (generators, every CI lint, workflow suites)
//   2. windows    incremental build of CI's target set (read from ci.yml) in build/windows-x64-release, log captured;
//                 its warnings are merged into build/windows-x64-release/krate-warnings.json
//   3. bundles    tools/check-bundle.js + the SDK validator on each plugin bundle built (CI does this)
//   4. linux      the same targets in WSL (~/lin-verify, GCC, 8 jobs); ledger ~/lin-verify/krate-warnings.json
//
// The ledger holds the warnings of every object on disk, so a warning stays red until the code that printed it is
// recompiled without it, however many incremental builds pass in between:
//   - Linux (Ninja prints each edge's output under its "[n/m] <description>" line): keyed by build edge. An edge
//     rebuilt in this run replaces its entry; an edge whose output is gone drops it.
//   - Windows (MSBuild names no translation unit): keyed by project + location. An entry is dropped when its source
//     file or its .vcxproj changed after it was recorded (both make every affected file recompile), unless the
//     run printed it again.
//   - An object built OUTSIDE the check (newer than the ledger) left no log, so it is deleted first and recompiled.
//   - No ledger yet (first run, or a wiped build dir), or --full: a clean rebuild records the baseline.
//
// It refuses a dirty tracked tree (a PR carries commits, not the working tree). Every run writes
// <git-dir>/krate-pre-pr.json {head, base, verdict, steps}; tools/hooks/guard-pre-pr.js blocks `git push` and
// `gh pr create` unless that record is green for HEAD.
//
// Building a plugin target installs it into the VST3 folder, so --plan lists the plugins the user must unload, and a
// run that builds any refuses to start without --unloaded (passed only after the user confirmed it).
//
// Usage:
//   node tools/pre-pr-check.js --plan [--base <ref>] [--full]   # what it would check, build and install
//   node tools/pre-pr-check.js [--unloaded] [--base <ref>] [--full]   # run it (run in the background)
//   node tools/pre-pr-check.js --self-test
//   --base  what the PR is measured against (default: merge-base of HEAD and origin/main)
//   --full  discard both ledgers and rebuild both trees clean
//   --linux-only  only the Linux build + ledger (the user vouched for Windows); installs nothing, needs no unload
// Exit codes: 0 = green, 1 = red, 2 = usage / precondition.
// ==============================================================================
'use strict';

const { execFileSync, spawnSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { parse: parseWarnings } = require('./check-build-warnings');

const ROOT = path.resolve(__dirname, '..');
const CMAKE = process.platform === 'win32' ? 'C:/Program Files/CMake/bin/cmake.exe' : 'cmake';
const BUILD_DIR = 'build/windows-x64-release';
const LINUX_TREE = '~/lin-verify';
const LINUX_JOBS = 8;
const LEDGER = 'krate-warnings.json';
const RECORD = 'krate-pre-pr.json';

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
    // `code` is the guard of the ci:<platform> pull-request labels (a labelled PR that changes sources fails), not a
    // build area: it selects nothing.
    delete filters.code;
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

/// CI's selection for the changed paths: { areas, targets, bundles }.
function planFor(changed, ci) {
    // As ci.yml's detect-changes: a plugin's version.json, CHANGELOG.md and installers/ alone do not mark it changed.
    const isPlugin = (area) => ci.plugins.some((p) => p.key === area);
    const releaseOnly = (p) => /^plugins\/[^/]+\/(version\.json|CHANGELOG\.md|installers\/.*)$/.test(p);
    const hit = (area) => (ci.filters[area] || []).some((re) =>
        changed.some((p) => re.test(p) && !(isPlugin(area) && releaseOnly(p))));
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
    return { areas, targets, bundles };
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
// Warning ledgers
// ------------------------------------------------------------------------------------------------------------------

const isPath = (f) => /^[a-z]:[\\/]/i.test(f) || f.startsWith('/');
const warningKey = (w) => [w.project || '', w.file.replace(/\\/g, '/').toLowerCase(), w.line, w.code, w.msg].join('|');
const pick = ({ file, line, code, msg, project }) => ({ file, line, code, msg, project });

/// Windows ledger merge. old: [{file, line, code, msg, project, at}]; current: this run's parseWarnings(log, true).
/// An old entry survives while neither its source file nor its project file changed after it was recorded:
/// a change to either makes MSBuild recompile everything it affects, and this run's log then speaks for it.
/// mtimeOf(path) -> ms, or null when the file is gone (an entry for a deleted file is dropped).
function mergeWindows(old, current, now, mtimeOf) {
    const out = new Map();
    for (const w of old) {
        const changed = [w.file, w.project].some((f) => f && isPath(f) && (mtimeOf(f) ?? Infinity) > w.at);
        if (!changed) out.set(warningKey(w), w);
    }
    for (const w of current) out.set(warningKey(w), { ...pick(w), at: now });
    return [...out.values()];
}

/// The build edges of a Ninja log and the warnings each printed: Map<description, warning[]>. Without a smart
/// terminal Ninja prints "[n/m] <description>" when an edge finishes, then (after "FAILED: ..." on failure) its output.
function linuxEdges(logText) {
    const chunks = new Map();
    let cur = null;
    for (const line of logText.split(/\r?\n/)) {
        const m = /^\[\d+\/\d+\] (.+)$/.exec(line);
        if (m) chunks.set((cur = m[1].trim()), []);
        else if (cur) chunks.get(cur).push(line);
    }
    const edges = new Map();
    for (const [desc, ls] of chunks) edges.set(desc, parseWarnings(ls.join('\n')).map(pick));
    return edges;
}

/// The file an edge description names ("Building CXX object <obj>", "Linking CXX executable <bin>").
const edgeOutput = (desc) => desc.split(/\s+/).pop();

/// Linux ledger merge. old: {description: warning[]}. An edge rebuilt in this run replaces its entry; an edge not
/// rebuilt keeps it while its output exists (exists(outputPath) -> bool).
function mergeLinux(old, edges, exists) {
    const out = {};
    for (const [d, ws] of Object.entries(old)) if (!edges.has(d) && exists(edgeOutput(d))) out[d] = ws;
    for (const [d, ws] of edges) if (ws.length) out[d] = ws;
    return out;
}

/// "file:line: code msg" with the repo prefix (Windows or WSL spelling) removed.
function describe(w) {
    const posixRoot = ROOT.replace(/\\/g, '/');
    const prefixes = [posixRoot, `/mnt/${posixRoot[0].toLowerCase()}${posixRoot.slice(2)}`].map((p) => `${p.toLowerCase()}/`);
    let f = (w.file || '').replace(/\\/g, '/');
    const hit = prefixes.find((p) => f.toLowerCase().startsWith(p));
    if (hit) f = f.slice(hit.length);
    const where = f ? `${f}${w.line ? `:${w.line}` : ''}: ` : '';
    return `${where}warning ${w.code ? `${w.code}: ` : ''}${w.msg}`;
}

/// The .obj / .pch files under dir modified after sinceMs: built outside the check, so their warnings were never
/// logged.
function windowsObjectsNewerThan(dir, sinceMs) {
    const out = [];
    for (const e of fs.readdirSync(dir, { recursive: true, withFileTypes: true })) {
        if (!e.isFile() || !/\.(obj|pch)$/i.test(e.name)) continue;
        const f = path.join(e.parentPath ?? e.path, e.name);
        if (fs.statSync(f).mtimeMs > sinceMs) out.push(f);
    }
    return out;
}

/// Runs a bash command in WSL (or locally off Windows). Returns { status, stdout }.
function linuxShell(cmd, input) {
    const [exe, args] = process.platform === 'win32' ? ['wsl', ['-e', 'bash', '-lc', cmd]] : ['bash', ['-lc', cmd]];
    const r = spawnSync(exe, args, { cwd: ROOT, input, maxBuffer: 64 << 20, windowsHide: true });
    return { status: r.error ? -1 : r.status, stdout: r.stdout ? r.stdout.toString() : '' };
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
        { areas: ['gradus'], targets: ['Gradus', 'gradus_tests', 'validator'], bundles: ['Gradus'] });
    check('iterum extras keep the validator once', planFor(['plugins/iterum/src/a.cpp'], ci).targets,
        ['Iterum', 'plugin_tests', 'approval_tests', 'validator']);
    check('docs only', planFor(['README.md', 'specs/x/plan.md', '.github/workflows/site.yml'], ci),
        { areas: [], targets: [], bundles: [] });
    check('version bump and installers only', planFor(['plugins/gradus/version.json', 'plugins/vorago/CHANGELOG.md',
        'plugins/membrum/installers/windows/setup.iss'], ci),
        { areas: [], targets: [], bundles: [] });
    check('version bump beside a plugin change', planFor(['plugins/gradus/version.json', 'plugins/vorago/src/a.cpp'], ci),
        { areas: ['vorago'], targets: ['Vorago', 'vorago_tests', 'validator'], bundles: ['Vorago'] });
    check('dsp: dsp exes + every plugin, no shared_tests', planFor(['dsp/include/krate/dsp/core/a.h'], ci).targets,
        [...ci.dspTests, ...allPlugins]);
    check('shared: shared_tests + every plugin', planFor(['plugins/shared/src/ui/a.h'], ci).targets,
        [...ci.sharedTests, ...allPlugins]);
    check('infra (CMakeLists.txt): everything', planFor(['CMakeLists.txt'], ci).targets,
        [...ci.dspTests, ...ci.sharedTests, ...allPlugins]);

    const gradus = planFor(['plugins/gradus/src/ui/x.h'], ci);
    check('installs without --unloaded -> refused', installRefusal(gradus, false) !== null, true);
    check('refusal names the plugin', /Gradus/.test(installRefusal(gradus, false) || ''), true);
    check('installs with --unloaded -> runs', installRefusal(gradus, true), null);
    check('nothing built -> runs', installRefusal(planFor(['README.md'], ci), false), null);

    // Windows ledger.
    const proj = 'F:\\p\\build\\Gradus.vcxproj';
    const hdr = 'F:\\p\\plugins\\shared\\src\\ui\\a.h';
    const msvc = (file, n, project = proj) =>
        `${file}(${n},5): warning C4244: '=': conversion from 'double' to 'float' [${project}]`;
    const cur = (text) => parseWarnings(text, true);
    const mt = (table) => (f) => (f in table ? table[f] : null);
    const w1 = { file: hdr, line: 12, code: 'C4244', msg: "'=': conversion from 'double' to 'float'", project: proj, at: 100 };
    check('win: new warning recorded', mergeWindows([], cur(msvc(hdr, 12)), 100, mt({})).map(describe),
        [`${hdr.replace(/\\/g, '/')}:12: warning C4244: '=': conversion from 'double' to 'float'`]);
    check('win: unchanged file, not rebuilt -> kept', mergeWindows([w1], [], 200, mt({ [hdr]: 50, [proj]: 50 })).length, 1);
    check('win: file changed, not printed again -> dropped', mergeWindows([w1], [], 200, mt({ [hdr]: 150, [proj]: 50 })).length, 0);
    check('win: file changed, printed again -> kept, re-stamped',
        mergeWindows([w1], cur(msvc(hdr, 12)), 200, mt({ [hdr]: 150, [proj]: 50 })).map((w) => w.at), [200]);
    check('win: project file changed (flags) -> dropped', mergeWindows([w1], [], 200, mt({ [hdr]: 50, [proj]: 150 })).length, 0);
    check('win: file deleted -> dropped', mergeWindows([w1], [], 200, mt({ [proj]: 50 })).length, 0);
    check('win: same header in two projects -> two entries',
        mergeWindows([], cur(`${msvc(hdr, 12)}\n${msvc(hdr, 12, 'F:\\p\\build\\Ruinae.vcxproj')}`), 1, mt({})).length, 2);
    check('win: linker warning without a file path, project unchanged -> kept',
        mergeWindows(mergeWindows([], cur(`LINK : warning LNK4098: defaultlib 'LIBCMT' [${proj}]`), 100, mt({})), [], 200,
            mt({ [proj]: 50 })).length, 1);

    // Linux ledger.
    const log = [
        '[1/4] Building CXX object plugins/a/CMakeFiles/a.dir/x.cpp.o',
        "/mnt/f/p/plugins/a/x.cpp:3:7: warning: unused variable 'q' [-Wunused-variable]",
        '[2/4] Building CXX object plugins/a/CMakeFiles/a.dir/y.cpp.o',
        '[3/4] Building CXX object plugins/a/CMakeFiles/a.dir/z.cpp.o',
        'FAILED: plugins/a/CMakeFiles/a.dir/z.cpp.o',
        '/mnt/f/p/plugins/a/z.cpp:9:1: warning: no return [-Wreturn-type]',
        '/mnt/f/p/plugins/a/z.cpp:10:1: error: expected ;',
        '[4/4] Linking CXX executable bin/Release/a_tests',
    ].join('\n');
    const edges = linuxEdges(log);
    check('linux: every edge seen', [...edges.keys()].map(edgeOutput),
        ['plugins/a/CMakeFiles/a.dir/x.cpp.o', 'plugins/a/CMakeFiles/a.dir/y.cpp.o', 'plugins/a/CMakeFiles/a.dir/z.cpp.o',
            'bin/Release/a_tests']);
    check('linux: warnings go to their edge', [...edges.values()].map((ws) => ws.length), [1, 0, 1, 0]);
    const yDesc = 'Building CXX object plugins/a/CMakeFiles/a.dir/y.cpp.o';
    const oldW = [{ file: '/mnt/f/p/plugins/a/y.cpp', line: 1, code: '-Wx', msg: 'old', project: '' }];
    check('linux: rebuilt clean -> entry cleared', Object.keys(mergeLinux({ [yDesc]: oldW }, edges, () => true)).includes(yDesc), false);
    const other = 'Building CXX object plugins/b/CMakeFiles/b.dir/w.cpp.o';
    check('linux: not rebuilt, output present -> kept', Object.keys(mergeLinux({ [other]: oldW }, edges, () => true)).includes(other), true);
    check('linux: this run\'s warnings recorded', Object.keys(mergeLinux({}, edges, () => true)).map(edgeOutput),
        ['plugins/a/CMakeFiles/a.dir/x.cpp.o', 'plugins/a/CMakeFiles/a.dir/z.cpp.o']);
    check('linux: not rebuilt, output gone -> dropped', Object.keys(mergeLinux({ [other]: oldW }, new Map(), () => false)), []);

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
    const o = { plan: false, full: false, unloaded: false, linuxOnly: false, base: null };
    for (let i = 0; i < argv.length; ++i) {
        const a = argv[i];
        if (a === '--plan') o.plan = true;
        else if (a === '--full') o.full = true;
        else if (a === '--unloaded') o.unloaded = true;
        else if (a === '--linux-only') o.linuxOnly = true;
        else if (a === '--base' && argv[i + 1]) o.base = argv[++i];
        else {
            console.log(`usage: unknown argument ${a} (node tools/pre-pr-check.js [--plan] [--unloaded] [--linux-only] [--base <ref>] [--full])`);
            process.exit(2);
        }
    }
    return o;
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
const mtimeOf = (f) => { try { return fs.statSync(f).mtimeMs; } catch { return null; } };

/// The ledger's warnings as a step result: red with the list when any remain.
function ledgerVerdict(entries, wasCarried) {
    if (!entries.length) return { status: 'green', detail: 'ledger empty: no warning in any object of this tree' };
    const shown = entries.slice(0, 30).map((e) => `${describe(e.w)}${wasCarried(e) ? '  (from an earlier build)' : ''}`);
    if (entries.length > shown.length) shown.push(`... and ${entries.length - shown.length} more`);
    return { status: 'red', detail: [`${entries.length} warning(s) in the ledger:`, ...shown].join('\n') };
}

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

    const branchPaths = lines(git(['diff', '--name-only', `${base}...HEAD`]));
    const plan = planFor(branchPaths, ci);
    const building = plan.targets.length > 0;

    // Each tree: a ledger (incremental build) or none / --full (clean rebuild records the baseline).
    const winLedgerFile = path.join(ROOT, BUILD_DIR, LEDGER);
    const winLedgerAt = o.full ? null : mtimeOf(winLedgerFile);
    const winOutside = building && !o.linuxOnly && winLedgerAt !== null && fs.existsSync(path.join(ROOT, BUILD_DIR))
        ? windowsObjectsNewerThan(path.join(ROOT, BUILD_DIR), winLedgerAt) : [];
    const linLedger = `${LINUX_TREE}/${LEDGER}`;
    const linProbe = building && !o.full
        ? linuxShell(`if [ -f ${linLedger} ]; then find ${LINUX_TREE} \\( -name '*.o' -o -name '*.gch' \\) -newer ${linLedger} | wc -l; else echo none; fi`).stdout.trim()
        : 'none';
    const linBaseline = linProbe === 'none' || !/^\d+$/.test(linProbe);
    const mode = (baseline, outside) => (baseline
        ? 'clean rebuild (no ledger yet, or --full): records the baseline, slow once'
        : `incremental; ${outside} object(s) built outside the check get recompiled`);

    console.log('pre-PR check');
    console.log(`  HEAD      ${short(head)} (${branch})`);
    console.log(`  base      ${short(base)} (${o.base ? `--base ${o.base}` : 'merge-base with origin/main'})`);
    console.log(`  changed   ${branchPaths.length} paths on the branch`);
    console.log(`  CI areas  ${plan.areas.join(', ') || 'none (CI builds nothing)'}`);
    console.log(`  targets   ${plan.targets.join(' ') || 'none'}`);
    console.log(`  windows   ${o.linuxOnly ? 'skipped (--linux-only): no lints, build or bundles' : building ? mode(winLedgerAt === null, winOutside.length) : 'none'}`);
    console.log(`  linux     ${building ? `${mode(linBaseline, linProbe)} (${LINUX_TREE}, ${LINUX_JOBS} jobs${o.linuxOnly ? '' : ', after Windows'})` : 'none'}`);
    const installs = o.linuxOnly ? [] : plan.bundles;
    console.log(`  installs  ${installs.join(', ') || 'none'}${installs.length ? '  <- the user must unload these plugins first' : ''}`);
    if (o.plan) process.exit(0);

    const refusal = installRefusal(plan, o.unloaded || o.linuxOnly);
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
    const buildStep = (name, log, run) => step(name, () => {
        const s = run();
        return s === 0 ? { status: 'green', log } : { status: 'red', log, detail: errorLines(log, 20) };
    });

    // 1. The commit gate over the whole branch (cheap, always in full).
    if (o.linuxOnly) {
        skip('lints', '--linux-only');
    } else {
        step('lints', () => {
            const log = path.join(out, 'lints.log');
            const s = runLogged(process.execPath, ['tools/hooks/guard-ci-gates.js', '--branch', base], log);
            return s === 0 ? { status: 'green', log } : { status: 'red', log, detail: tail(log, 40) };
        });
    }

    // 2. Windows: incremental build, warnings into the ledger.
    let windowsBuilt = false;
    if (o.linuxOnly) {
        skip('windows build', '--linux-only');
    } else if (!building) {
        skip('windows build', 'CI builds nothing for these paths');
    } else if (!fs.existsSync(path.join(ROOT, BUILD_DIR, 'CMakeCache.txt'))) {
        step('windows build', () => ({ status: 'red', detail: `${BUILD_DIR} is not configured: "${CMAKE}" --preset windows-x64-release` }));
    } else {
        for (const f of winOutside) fs.rmSync(f, { force: true });
        const log = path.join(out, 'windows-build.log');
        const runStart = Date.now();
        windowsBuilt = buildStep('windows build', log, () => runLogged(CMAKE, ['--build', BUILD_DIR, '--config', 'Release',
            ...(winLedgerAt === null ? ['--clean-first'] : []), '--target', ...plan.targets,
            '--', '-m:2', '-nr:false', '-v:minimal'], log)).status === 'green';
        step('windows warnings', () => {
            let old = [];
            if (winLedgerAt !== null) try { old = JSON.parse(fs.readFileSync(winLedgerFile, 'utf8')).entries || []; } catch { /* none */ }
            const merged = mergeWindows(old, parseWarnings(readLog(log), true), Date.now(), mtimeOf);
            fs.writeFileSync(winLedgerFile, JSON.stringify({ entries: merged }, null, 1));
            return ledgerVerdict(merged.map((w) => ({ w })), (e) => e.w.at < runStart);
        });
    }

    // 3. What CI's "Validate + resource-check built bundles" step runs.
    if (!windowsBuilt || !plan.bundles.length) {
        skip('bundles', o.linuxOnly ? '--linux-only' : plan.bundles.length ? 'needs a green Windows build' : 'no plugin built');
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

    // 4. GCC: the Linux CI leg. After the Windows build, never beside it.
    if (!building) {
        skip('linux build', 'CI builds nothing for these paths');
    } else {
        const log = path.join(out, 'linux-build.log');
        const prune = linBaseline ? ''
            : `n=$(find ${LINUX_TREE} \\( -name '*.o' -o -name '*.gch' \\) -newer ${linLedger} -print -delete | wc -l); ` +
              'echo pre-pr-check: deleted $n objects built outside the check; ';
        const shell = `${prune}cmake --build ${LINUX_TREE} --parallel ${LINUX_JOBS}${linBaseline ? ' --clean-first' : ''} ` +
            `--target ${plan.targets.join(' ')} 2>&1`;
        buildStep('linux build', log, () => {
            const fd = fs.openSync(log, 'w');
            const [exe, args] = process.platform === 'win32' ? ['wsl', ['-e', 'bash', '-lc', shell]] : ['bash', ['-lc', shell]];
            const r = spawnSync(exe, args, { cwd: ROOT, stdio: ['ignore', fd, fd], windowsHide: true });
            fs.closeSync(fd);
            return r.error ? -1 : r.status;
        });
        step('linux warnings', () => {
            let old = {};
            if (!linBaseline) try { old = JSON.parse(linuxShell(`cat ${linLedger}`).stdout || '{}').edges || {}; } catch { /* none */ }
            const edges = linuxEdges(readLog(log));
            const carried = Object.keys(old).filter((d) => !edges.has(d));
            const present = new Set(lines(linuxShell(`cd ${LINUX_TREE} && while IFS= read -r f; do [ -e "$f" ] && echo "$f"; done`,
                carried.map(edgeOutput).join('\n')).stdout));
            const merged = mergeLinux(old, edges, (f) => present.has(f));
            const w = linuxShell(`cat > ${linLedger}`, JSON.stringify({ edges: merged }, null, 1));
            if (w.status !== 0) return { status: 'red', detail: `could not write ${linLedger}` };
            const entries = Object.entries(merged).flatMap(([d, ws]) => ws.map((x) => ({ w: x, d })));
            return ledgerVerdict(entries, (e) => !edges.has(e.d));
        });
    }

    const failed = steps.filter((s) => s.status === 'red').map((s) => s.name);
    const verdict = failed.length ? 'red' : 'green';
    fs.writeFileSync(recordFile, JSON.stringify({
        head, base, branch, verdict, failed, linuxOnly: o.linuxOnly, when: new Date().toISOString(), logs: out,
        steps: steps.map(({ name, status, ms, log }) => ({ name, status, seconds: Math.round(ms / 1000), log })),
    }, null, 2));

    console.log('\nsummary');
    for (const s of steps) console.log(`  ${s.status.padEnd(7)} ${s.name.padEnd(17)} ${mmss(s.ms)}`);
    console.log(verdict === 'green'
        ? `PRE-PR GREEN ${short(head)}: git push / gh pr create is unblocked for this commit`
        : `PRE-PR RED ${short(head)}: ${failed.join(', ')} (logs: ${out}). Fix, commit, run again.`);
    process.exit(verdict === 'green' ? 0 : 1);
}

if (process.argv[2] === '--self-test') selfTest();
else main();
