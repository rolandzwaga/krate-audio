#!/usr/bin/env node
// ==============================================================================
// affected-tests.js  —  which test cases can a change reach?
// ==============================================================================
// tools/run-gate.js and tools/run-cpu-tests.js run ONLY the cases this module selects (default --scope affected);
// a whole-suite run needs --scope all and a "# gate-all-ok: <reason>" comment (tools/hooks/guard-test-scope.js,
// tools/lint-test-scope.js). CI keeps whole suites (the CI env var makes --scope all the default there).
//
// WHY: "run only the tests the change set can reach" was a CLAUDE.md rule and a memory note, and runs still covered
// whole executables (a close-out gate of nine suites ran 6 h on code the change never touched, 2026-11-23). The user
// asked for a mechanical check, as for clang-tidy (tools/tidy-changed-files.js).
//
// A test case is affected when the source file that defines it (Catch2's own listing: --list-tests --reporter xml)
// is in the reach of the change:
//   - the changed files themselves (staged + unstaged + untracked vs --base, default HEAD);
//   - a changed X.cpp also seeds its X.h / X.hpp (a test exercises a compiled source through its header);
//   - a changed non-source file (preset, golden, doc, data) seeds every TEST source whose string literals name its
//     basename or two consecutive directories of its path (e.g. "resources/presets"): tests that read files are
//     consumers too. A file under plugins/<p>/ only reaches plugins/<p>/ tests and the shared test areas;
//   - then every file that (transitively) #includes something reached (include strings resolved by path suffix, only
//     inside the includer's own plugin or the shared areas, as tools/header-consumers.js does).
// A changed CMakeLists.txt / *.cmake / CMakePresets.json counts only through the lines it changed: a line that sets
// compile or link configuration (flags, definitions, include dirs, libraries, packages, standards) reaches every source
// under that CMakeLists' directory, or everything when the file is the root CMakeLists.txt, CMakePresets.json or under
// cmake/ (build-wide). Source-list lines and test registrations reach nothing beyond the files they name, which are
// changed files themselves (2026-11-23: an AU plist configure_file in cmake/KratePlugin.cmake and new test files in
// test CMakeLists made a "build-wide" CPU lane of every suite). A configuration line inside a target command
// (target_link_libraries, target_include_directories, set_target_properties, ...) whose targets are all executables
// that same CMake file defines reaches only the files those executables compile, with no include propagation: nothing
// links an executable (2026-12-01: the preset generators' link and include lines in the root CMakeLists.txt made every
// suite's CPU lane build-wide).
//
// CLI (dry run, shows the reach):  node tools/affected-tests.js [--base <ref>]
// ==============================================================================
'use strict';
const fs = require('fs');
const path = require('path');
const { execFileSync, spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..');
const SRC = /\.(cpp|cc|cxx|h|hpp|hh|inl)$/i;
const SCAN_ROOTS = ['dsp', 'plugins', 'tests', 'tools/membrum-fit'];
const SKIP_DIR = /^(build|_deps|extern|node_modules|\.git|\..*)$/;
const CMAKE_FILE = /(^|\/)CMakeLists\.txt$|\.cmake$|^CMakePresets\.json$/;
const GLOBAL_CMAKE = /^(CMakeLists\.txt|CMakePresets\.json)$|^cmake\//;
// A CMake line that changes how code compiles or links.
const BUILD_CONFIG = /\b(add_compile_options|target_compile_options|add_compile_definitions|target_compile_definitions|add_definitions|add_link_options|target_link_options|target_link_libraries|link_libraries|target_include_directories|include_directories|target_compile_features|set_source_files_properties|set_target_properties|set_property|FetchContent_\w+|find_package|CMAKE_\w*FLAGS\w*|CMAKE_CXX_STANDARD|CMAKE_BUILD_TYPE|COMPILE_OPTIONS|COMPILE_DEFINITIONS|INTERPROCEDURAL_OPTIMIZATION|"configurePresets"|"cacheVariables")\b|-f[a-z-]+|\/fp:|\/arch:/;

// A property set on named source files only: it reaches those files, not the directory.
const FILE_SCOPED = /set_source_files_properties|PROPERTIES\s+COMPILE_(OPTIONS|DEFINITIONS|FLAGS)/;

// One CMake line without its comment: a '#' outside a quoted argument ("-W#pragma-messages" is not a comment).
function stripCmakeComment(line) {
    let quoted = false;
    for (let i = 0; i < line.length; ++i) {
        if (line[i] === '\\') ++i;
        else if (line[i] === '"') quoted = !quoted;
        else if (line[i] === '#' && !quoted) return line.slice(0, i);
    }
    return line;
}

// The CMake commands of a text, comments dropped: [{ name, args, start, end }] (1-based lines, inclusive).
function cmakeCommands(text) {
    const cmds = [];
    let cur = null;
    let depth = 0;
    text.split(/\r?\n/).forEach((raw, i) => {
        const line = stripCmakeComment(raw);
        let j = 0;
        if (!cur) {
            const m = /^\s*([A-Za-z_]\w*)\s*\(/.exec(line);
            if (!m) return;
            cur = { name: m[1].toLowerCase(), start: i + 1, body: '' };
            j = m[0].length;
            depth = 1;
        }
        for (; j < line.length; ++j) {
            if (line[j] === '(') ++depth;
            else if (line[j] === ')' && --depth === 0) break;
            cur.body += line[j];
        }
        cur.body += ' ';
        if (depth === 0) {
            const args = cur.body.split(/\s+/).filter(Boolean).map((a) => a.replace(/^"|"$/g, ''));
            cmds.push({ name: cur.name, args, start: cur.start, end: i + 1 });
            cur = null;
        }
    });
    return cmds;
}

// The add_executable targets of a command list -> the repo-relative files each compiles, or null when a source cannot
// be resolved (a list variable, a generator expression, a directory variable other than the source dirs).
function cmakeExecutables(cmds, dir) {
    const out = new Map();
    for (const c of cmds) {
        if (c.name !== 'add_executable' || !c.args.length) continue;
        let files = [];
        for (const a of c.args.slice(1)) {
            let m;
            if (/^(WIN32|MACOSX_BUNDLE|EXCLUDE_FROM_ALL)$/.test(a)) continue;
            if (/^(IMPORTED|ALIAS)$/.test(a)) { files = null; break; }
            if ((m = /^\$\{(?:CMAKE_SOURCE_DIR|PROJECT_SOURCE_DIR)\}\/(.+)$/.exec(a))) files.push(path.posix.normalize(m[1]));
            else if ((m = /^\$\{CMAKE_CURRENT_SOURCE_DIR\}\/(.+)$/.exec(a))) files.push(path.posix.normalize(dir + m[1]));
            else if (/^\$\{[a-z0-9]\w*_SOURCE_DIR\}\//.test(a)) continue;  // a fetched dependency's file (vst3sdk_SOURCE_DIR)
            else if (/[$<>]/.test(a)) { files = null; break; }
            else files.push(path.posix.normalize(dir + a));
        }
        out.set(c.args[0], files);
    }
    return out;
}

// The targets a target command configures, or null for any other command.
function commandTargets(cmd) {
    if (cmd.name === 'set_target_properties') {
        const k = cmd.args.indexOf('PROPERTIES');
        return k > 0 ? cmd.args.slice(0, k) : null;
    }
    return /^target_/.test(cmd.name) && cmd.args.length ? [cmd.args[0]] : null;
}

// The changed lines (+/-) of one CMake file vs base, each with the command it sits in (the new text's for an added
// line, the base text's for a removed one), and the file's add_executable targets in either text. Comments and blanks
// dropped; an untracked file: all its lines.
function cmakeChanges(file, base) {
    const git = (args) => {
        try { return execFileSync('git', args, { cwd: ROOT, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] }); } catch { return ''; }
    };
    const dir = path.posix.dirname(file) === '.' ? '' : path.posix.dirname(file) + '/';
    let newText = '';
    try { newText = fs.readFileSync(path.join(ROOT, file), 'utf8'); } catch { newText = ''; }
    const oldText = git(['show', `${base}:${file}`]);
    const diff = git(['diff', '-U0', base, '--', file]);
    const sides = { old: [oldText.split(/\r?\n/), cmakeCommands(oldText)], new: [newText.split(/\r?\n/), cmakeCommands(newText)] };
    const picks = [];  // [side, 1-based line]
    if (diff.trim()) {
        for (const m of diff.matchAll(/^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@/gm)) {
            const oldCount = m[2] === undefined ? 1 : +m[2];
            const newCount = m[4] === undefined ? 1 : +m[4];
            for (let k = 0; k < oldCount; ++k) picks.push(['old', +m[1] + k]);
            for (let k = 0; k < newCount; ++k) picks.push(['new', +m[3] + k]);
        }
    } else {
        sides.new[0].forEach((_, k) => picks.push(['new', k + 1]));
    }
    const lines = picks.map(([side, no]) => {
        const [text, cmds] = sides[side];
        return { text: stripCmakeComment(text[no - 1] || '').trim(), cmd: cmds.find((c) => c.start <= no && no <= c.end) || null };
    }).filter((l) => l.text);
    const executables = cmakeExecutables(sides.old[1], dir);
    for (const [target, files] of cmakeExecutables(sides.new[1], dir)) {
        const prev = executables.get(target);
        executables.set(target, prev === undefined ? files : (prev && files ? [...new Set([...prev, ...files])] : null));
    }
    return { lines, executables };
}

const norm = (p) => p.replace(/\\/g, '/');
const relOf = (abs) => norm(path.relative(ROOT, abs));

function changedFiles(base = 'HEAD') {
    const git = (args) => execFileSync('git', args, { cwd: ROOT, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] })
        .split(/\r?\n/).map((s) => norm(s.trim())).filter(Boolean);
    return [...new Set([...git(['diff', '--name-only', base]), ...git(['ls-files', '--others', '--exclude-standard'])])];
}

let graphCache = null;
function graph() {
    if (graphCache) return graphCache;
    const files = [];
    const walk = (dir) => {
        let entries;
        try { entries = fs.readdirSync(dir, { withFileTypes: true }); } catch { return; }
        for (const e of entries) {
            const p = path.join(dir, e.name);
            if (e.isDirectory()) { if (!SKIP_DIR.test(e.name)) walk(p); }
            else if (SRC.test(e.name)) files.push(relOf(p));
        }
    };
    for (const r of SCAN_ROOTS) walk(path.join(ROOT, r));
    const area = (f) => { const m = /^plugins\/([^/]+)\//.exec(f); return m && m[1] !== 'shared' ? `plugins/${m[1]}` : 'shared'; };
    const byTail = new Map();
    for (const f of files) { const b = path.posix.basename(f); if (!byTail.has(b)) byTail.set(b, []); byTail.get(b).push(f); }
    const includers = new Map();
    const text = new Map();
    for (const f of files) {
        let s;
        try { s = fs.readFileSync(path.join(ROOT, f), 'utf8'); } catch { continue; }
        text.set(f, s);
        for (const m of s.matchAll(/^\s*#\s*include\s*[<"]([^>"]+)[>"]/gm)) {
            const inc = norm(m[1]);
            for (const t of byTail.get(path.posix.basename(inc)) || []) {
                if (area(t) !== 'shared' && area(t) !== area(f)) continue;
                if (t === inc || t.endsWith('/' + inc)) { if (!includers.has(t)) includers.set(t, new Set()); includers.get(t).add(f); }
            }
        }
    }
    graphCache = { files, includers, text };
    return graphCache;
}

// Strings a test that reads a non-source file would contain: its basename, and each pair of consecutive directories
// below the top-level one ("plugins", "dsp", "specs", ...).
function dataTokens(file) {
    const segs = file.split('/');
    const dirs = segs.slice(1, -1);
    const out = [segs[segs.length - 1]];
    for (let i = 0; i + 1 < dirs.length; ++i) out.push(`${dirs[i]}/${dirs[i + 1]}`);
    return out;
}

// { changed, buildWide: <file>|null, reached: Set<repo-relative file> }
function reach(base = 'HEAD', changedOverride = null) {
    const changed = changedOverride || changedFiles(base);
    const cmakeScopes = [];   // directories whose every source a compile-config CMake change reaches
    const namedByCmake = [];  // [dir, basename]: a file-scoped property (set_source_files_properties) names its files
    const compiledBy = new Set();  // the files of executables a target-scoped configuration change reaches
    for (const f of changed.filter((c) => CMAKE_FILE.test(c))) {
        const { lines, executables } = cmakeChanges(f, base);
        const exeFiles = (l) => {
            const targets = l.cmd && commandTargets(l.cmd);
            const files = targets ? targets.map((t) => executables.get(t)) : [];
            return files.length && files.every(Array.isArray) ? files.flat() : null;
        };
        const config = lines.filter((l) => BUILD_CONFIG.test(l.text));
        if (!config.length) continue;
        const dir = path.posix.dirname(f) === '.' ? '' : path.posix.dirname(f) + '/';
        const wide = config.filter((l) => !FILE_SCOPED.test(l.text) && !exeFiles(l));
        for (const l of config) if (!FILE_SCOPED.test(l.text)) for (const file of exeFiles(l) || []) compiledBy.add(file);
        if (!wide.length) {
            if (config.some((l) => FILE_SCOPED.test(l.text))) {
                for (const l of lines) for (const m of l.text.matchAll(/[\w${}./-]+\.(?:cpp|cc|cxx|h|hpp)\b/g)) namedByCmake.push([dir, path.posix.basename(m[0])]);
            }
            continue;
        }
        if (GLOBAL_CMAKE.test(f)) return { changed, buildWide: f, reached: null };
        cmakeScopes.push(dir);
    }
    const g = graph();
    const seeds = new Set();
    for (const d of cmakeScopes) for (const file of g.text.keys()) if (file.startsWith(d)) seeds.add(file);
    for (const [d, b] of namedByCmake) for (const file of g.text.keys()) if (file.startsWith(d) && path.posix.basename(file) === b) seeds.add(file);
    for (const f of changed) {
        if (CMAKE_FILE.test(f)) continue;
        if (SRC.test(f)) {
            seeds.add(f);
            if (/\.(cpp|cc|cxx)$/i.test(f)) {
                for (const ext of ['.h', '.hpp']) {
                    const h = f.replace(/\.(cpp|cc|cxx)$/i, ext);
                    if (g.text.has(h)) seeds.add(h);
                }
            }
        } else {
            // Only test sources read data files, and they name them in string literals. A plugin's file is read by
            // that plugin's tests (or the shared test helpers), never another plugin's.
            const owner = /^plugins\/([^/]+)\//.exec(f);
            const inScope = (file) => /(^|\/)tests\//.test(file)
                && (!owner || owner[1] === 'shared' || file.startsWith(`plugins/${owner[1]}/`) || !/^plugins\/(?!shared\/)/.test(file));
            const literals = dataTokens(f).map((t) => new RegExp(`"[^"\\n]*${t.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}[^"\\n]*"`));
            for (const [file, s] of g.text) if (inScope(file) && literals.some((re) => re.test(s))) seeds.add(file);
        }
    }
    const reached = new Set(seeds);
    const queue = [...seeds];
    while (queue.length) {
        for (const up of g.includers.get(queue.pop()) || []) if (!reached.has(up)) { reached.add(up); queue.push(up); }
    }
    for (const file of compiledBy) reached.add(file);
    return { changed, buildWide: null, reached };
}

const decodeXml = (s) => s.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&apos;/g, "'")
    .replace(/&#(\d+);/g, (_, d) => String.fromCodePoint(+d)).replace(/&amp;/g, '&');

// Every case the filter selects in one executable, with its defining file: [{ name, file }] (file repo-relative),
// or null when the listing fails.
function listCases(exePath, filter, extraArgs = []) {
    const r = spawnSync(exePath, [filter, '--list-tests', '--reporter', 'xml', '--order', 'decl', ...extraArgs],
        { encoding: 'utf8', maxBuffer: 256 * 1024 * 1024, windowsHide: true });
    if (r.status !== 0 && !r.stdout) return null;
    const out = [];
    for (const m of (r.stdout || '').matchAll(/<TestCase>([\s\S]*?)<\/TestCase>/g)) {
        const name = /<Name>([\s\S]*?)<\/Name>/.exec(m[1]);
        const file = /<File>([\s\S]*?)<\/File>/.exec(m[1]);
        if (!name) continue;
        out.push({ name: decodeXml(name[1]), file: file ? relOf(path.resolve(decodeXml(file[1]))) : '' });
    }
    return out;
}

const isAffected = (r, file) => !r.reached || r.reached.has(file);

module.exports = { changedFiles, reach, listCases, isAffected, dataTokens };

if (require.main === module) {
    const argv = process.argv.slice(2);
    const i = argv.indexOf('--base');
    const base = i >= 0 ? argv[i + 1] : 'HEAD';
    const r = reach(base);
    console.log(`changed since ${base}: ${r.changed.length} file(s)`);
    for (const f of r.changed) console.log(`  ${f}`);
    if (r.buildWide) { console.log(`build-wide change (${r.buildWide}): every test case is affected`); process.exit(0); }
    const tus = [...r.reached].filter((f) => /(^|\/)tests\//.test(f) && /\.(cpp|cc|cxx)$/i.test(f)).sort();
    console.log(`test TUs in reach: ${tus.length}`);
    for (const t of tus) console.log(`  ${t}`);
}
