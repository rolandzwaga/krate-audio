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
//     consumers too. A file under plugins/<p>/ only reaches plugins/<p>/ tests and the shared test areas (the same for
//     the Krate Demo fixture, apps/krate-demo/fixture-plugin, and the Krate Demo host, apps/krate-demo/host);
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
// The TIMING reach (opts.timing, used by tools/run-cpu-tests.js) is narrower: state, preset, controller and editor
// work does not seed it, and a changed plugin source seeds it only when a changed line can touch the audio path (see
// "The timing reach" below).
//
// CLI (dry run, shows the reach):  node tools/affected-tests.js [--base <ref>] [--timing]
//                                  node tools/affected-tests.js --self-test
// ==============================================================================
'use strict';
const fs = require('fs');
const path = require('path');
const { execFileSync, spawnSync } = require('child_process');

const ROOT = path.resolve(__dirname, '..');
const SRC = /\.(cpp|cc|cxx|h|hpp|hh|inl)$/i;
// apps/krate-demo/fixture-plugin: the Krate Demo fixture plugin (phase 3); apps/krate-demo/host: the Krate Demo host
// (phase 5); apps/krate-demo/probes stays out (spike code).
const SCAN_ROOTS = ['dsp', 'plugins', 'tests', 'tools/membrum-fit', 'apps/krate-demo/fixture-plugin', 'apps/krate-demo/host'];
// The non-shared code areas: a product plugin's tree, the Krate Demo fixture (plan PD6) or the Krate Demo host. An
// include resolves only inside the includer's own area or the shared ones (dsp/, plugins/shared/, tests/,
// tools/membrum-fit/); one exception, one way: the host's tests may include the fixture (phase 5 plan PD13).
const OWN_AREA = /^(plugins\/(?!shared\/)[^/]+|apps\/krate-demo\/fixture-plugin|apps\/krate-demo\/host)\//;
const SKIP_DIR = /^(build|_deps|extern|node_modules|\.git|\..*)$/;
const CMAKE_FILE = /(^|\/)CMakeLists\.txt$|\.cmake$|^CMakePresets\.json$/;
const GLOBAL_CMAKE = /^(CMakeLists\.txt|CMakePresets\.json)$|^cmake\//;
// A CMake line that changes how code compiles or links.
const BUILD_CONFIG = /\b(add_compile_options|target_compile_options|add_compile_definitions|target_compile_definitions|add_definitions|add_link_options|target_link_options|target_link_libraries|link_libraries|target_include_directories|include_directories|target_compile_features|set_source_files_properties|set_target_properties|set_property|FetchContent_\w+|find_package|CMAKE_\w*FLAGS\w*|CMAKE_CXX_STANDARD|CMAKE_BUILD_TYPE|COMPILE_OPTIONS|COMPILE_DEFINITIONS|INTERPROCEDURAL_OPTIMIZATION|"configurePresets"|"cacheVariables")\b|-f[a-z-]+|\/fp:|\/arch:/;

// A property set on named source files only: it reaches those files, not the directory.
const FILE_SCOPED = /set_source_files_properties|PROPERTIES\s+COMPILE_(OPTIONS|DEFINITIONS|FLAGS)/;

// git's stdout, or '' when the command fails (a path the ref does not have).
function gitText(args) {
    try {
        return execFileSync('git', args, { cwd: ROOT, encoding: 'utf8', maxBuffer: 256 << 20, stdio: ['ignore', 'pipe', 'ignore'] });
    } catch { return ''; }
}

// A file's text in commit `ref`, or in the working tree when ref is null; '' when it does not exist there.
function fileAt(ref, file) {
    if (ref) return gitText(['show', `${ref}:${file}`]);
    try { return fs.readFileSync(path.join(ROOT, file), 'utf8'); } catch { return ''; }
}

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
function cmakeChanges(file, base, head = null) {
    const dir = path.posix.dirname(file) === '.' ? '' : path.posix.dirname(file) + '/';
    const newText = fileAt(head, file);
    const oldText = fileAt(base, file);
    const diff = gitText(['diff', '-U0', '--no-ext-diff', '--no-textconv', base, ...(head ? [head] : []), '--', file]);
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

// The files changed since base: in the working tree (untracked included), or in commit `head` when given.
function changedFiles(base = 'HEAD', head = null) {
    const git = (args) => execFileSync('git', args, { cwd: ROOT, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] })
        .split(/\r?\n/).map((s) => norm(s.trim())).filter(Boolean);
    if (head) return git(['diff', '--name-only', base, head]);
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
    graphCache = includeGraph(files, (f) => fs.readFileSync(path.join(ROOT, f), 'utf8'));
    return graphCache;
}

// The reverse include graph of `files`, each read through `read` (the self-test passes an in-memory tree).
function includeGraph(files, read) {
    const area = (f) => { const m = OWN_AREA.exec(f); return m ? m[1] : 'shared'; };
    const byTail = new Map();
    for (const f of files) { const b = path.posix.basename(f); if (!byTail.has(b)) byTail.set(b, []); byTail.get(b).push(f); }
    const includers = new Map();
    const text = new Map();
    for (const f of files) {
        let s;
        try { s = read(f); } catch { continue; }
        text.set(f, s);
        for (const m of s.matchAll(/^\s*#\s*include\s*[<"]([^>"]+)[>"]/gm)) {
            const inc = norm(m[1]);
            for (const t of byTail.get(path.posix.basename(inc)) || []) {
                const hostTestsToFixture = area(t) === 'apps/krate-demo/fixture-plugin' && f.startsWith('apps/krate-demo/host/tests/');
                if (area(t) !== 'shared' && area(t) !== area(f) && !hostTestsToFixture) continue;
                if (t === inc || t.endsWith('/' + inc)) { if (!includers.has(t)) includers.set(t, new Set()); includers.get(t).add(f); }
            }
        }
    }
    return { files, includers, text };
}

// The test executable a test TU is compiled into, or null (the dry run's "suites in reach").
function suiteOf(tu) {
    if (/^apps\/krate-demo\/fixture-plugin\/tests\//.test(tu)) return 'krate_demo_fixture_tests';
    if (/^apps\/krate-demo\/host\/tests\//.test(tu)) return 'krate_demo_host_tests';
    const d = /^dsp\/tests\/unit\/(core|primitives|processors|systems|effects)\//.exec(tu);
    if (d) return `dsp_${d[1]}_tests (or dsp_ieee_tests if listed there)`;
    const p = /^plugins\/([^/]+)\/tests\//.exec(tu);
    if (p) return p[1] !== 'iterum' ? `${p[1]}_tests` : tu.startsWith('plugins/iterum/tests/approval/') ? 'approval_tests' : 'plugin_tests';
    return null;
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

// { changed, buildWide: <file>|null, reached: Set<repo-relative file>, verdicts }
// opts.head: judge commit `head` against base instead of the working tree.
// opts.graph: an includeGraph() to use instead of the working tree's (the self-test).
// opts.timing: the timing reach (run-cpu-tests.js): only the changed files timingVerdict() keeps seed it; `verdicts`
// lists { file, timing, reason } for every changed file.
function reach(base = 'HEAD', changedOverride = null, opts = {}) {
    const { head = null, timing = false } = opts;
    const changed = changedOverride || changedFiles(base, head);
    const verdicts = timing ? changed.map((f) => ({ file: f, ...timingVerdict(f, base, head) })) : null;
    const seeding = verdicts ? verdicts.filter((v) => v.timing).map((v) => v.file) : changed;
    const cmakeScopes = [];   // directories whose every source a compile-config CMake change reaches
    const namedByCmake = [];  // [dir, basename]: a file-scoped property (set_source_files_properties) names its files
    const compiledBy = new Set();  // the files of executables a target-scoped configuration change reaches
    for (const f of seeding.filter((c) => CMAKE_FILE.test(c))) {
        const { lines, executables } = cmakeChanges(f, base, head);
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
        if (GLOBAL_CMAKE.test(f)) return { changed, buildWide: f, reached: null, verdicts };
        cmakeScopes.push(dir);
    }
    const g = opts.graph || graph();
    const seeds = new Set();
    for (const d of cmakeScopes) for (const file of g.text.keys()) if (file.startsWith(d)) seeds.add(file);
    for (const [d, b] of namedByCmake) for (const file of g.text.keys()) if (file.startsWith(d) && path.posix.basename(file) === b) seeds.add(file);
    for (const f of seeding) {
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
            // that plugin's tests (or the shared test helpers), never another plugin's; the same for the fixture (PD6).
            const owner = OWN_AREA.exec(f);
            const inScope = (file) => /(^|\/)tests\//.test(file)
                && (!owner || file.startsWith(`${owner[1]}/`) || !OWN_AREA.test(file));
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
    return { changed, buildWide: null, reached, verdicts };
}

// ---- The timing reach (run-cpu-tests.js; reach(..., { timing: true })) -------------------------------------------
// WHY: a timing case measures the audio path, and a file-level reach let state and preset work trigger whole timing
// suites (2026-12-01: Profundum's setState change touched processor.cpp, which seeds processor.h, which all ten
// Profundum timing TUs include). User: preset / state work must never trigger a timing run. Unknown stays timing-
// relevant: only the kinds below are left out, and any doubt counts as timing.
//
// 1. A changed file of one of these kinds never seeds the timing reach: it is not on the audio path.
const TIMING_EXEMPT = [
    [/^plugins\/[^/]+\/src\/(?:controller|ui|preset|update|state)\//, 'controller / editor / preset / update / state code'],
    [/^plugins\/[^/]+\/src\/(?:.*\/)?component_state[^/]*$/, 'the component-state codec'],
    [/^plugins\/[^/]+\/src\/(?:.*\/)?[^/]*_state\.(?:h|hpp|cpp)$/, 'a *_state source (state save / load)'],
    [/^tools\/[^/]*preset_generator\.cpp$/, 'a factory-preset generator'],
    [/(?:^|\/)resources\//, 'resources'],
    [/(?:^|\/)docs\//, 'docs'],
    [/^specs\//, 'specs'],
    [/\.md$/i, 'Markdown'],
    [/\.vstpreset$/i, 'a preset file'],
];
// 2. A changed test source seeds it only when it is a timing TU itself: it defines a case with one of these tags.
const TIMING_TAG = /\[(?:performance|perf|\.perf|benchmark|!benchmark|long)\]/;
const TEST_PATH = /(^|\/)tests?\//;
// 3. Any other plugin source (plugins/<p>/src) seeds it unless every changed code line is on the state path: inside a
//    function named here (the VST3 state and preset-transport entry points), or in a function, type or variable whose
//    every use in plugins/<p>/src is on the state path (inside such a function or type, or in an exempt file), judged
//    in the text the line belongs to (base for a removed line, head for an added one). #include, static_assert,
//    comments and blank lines change no timing. A file whose braces do not balance, or a line the parse cannot place,
//    counts as timing.
const STATE_ENTRY = /^(?:getState|setState|readComponentState|writeComponentState|copyComponentState|notify|setComponentState|handlePresetStateMessage|apply\w*State\w*To\w*|capture\w*State)$/;
//    The host's audio entry points are never on the state path, whatever else shares their name (a controller-side
//    `analyzer.process(...)` once made Innexus' Processor::process look like a state helper).
const AUDIO_ENTRY = /^(?:process|processParameterChanges|processEvents|setupProcessing|setActive|setProcessing|setBusArrangements)$/;
// 4. Everything else (dsp/, other tools, CMake, data files) seeds it as before.
const CONTROL = /^(?:if|for|while|switch|catch|return|sizeof|alignof|decltype|static_assert|new|delete|throw|constexpr)$/;

// Per line of a C++ text: { fn, cls, type, code } - the innermost enclosing function, that function's class (its
// `Type::` qualifier, else the type it is defined in; null for a free function), the innermost enclosing type (null
// outside any) and the line's code with comments and string contents removed. ok is false when the braces do not
// balance (an #if with a brace in both branches, a macro that opens a scope): such a file is not attributed at all.
function cxxScopes(text) {
    const inner = (stack, kind) => { for (let k = stack.length - 1; k >= 0; --k) if (stack[k].kind === kind) return stack[k]; return null; };
    const scopeOf = (head, stack) => {
        const h = head.replace(/\s+/g, ' ').trim();
        let m = h.match(/(?:^|\s)(?:struct|class|union|enum(?: class| struct)?) (?:alignas\([^)]*\) )?([A-Za-z_]\w*)[^()]*$/);
        if (m) return { kind: 'type', name: m[1] };
        m = h.match(/(?:^|\s)namespace(?:\s+(?:[A-Za-z_]\w*::)*([A-Za-z_]\w*))?\s*$/);
        if (m) return { kind: 'ns', name: m[1] || null };
        const sig = h.replace(/\)\s*(?:(?:const|noexcept|override|final|SMTG_OVERRIDE|&&?)\s*)*:(?!:).*$/, ')');  // ctor initializers
        m = sig.match(/(~?[A-Za-z_]\w*)\s*\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\)\s*(?:(?:const|noexcept(?:\([^)]*\))?|override|final|SMTG_OVERRIDE|&&?|->\s*[\w:<>,\s*&]+)\s*)*$/);
        const before = m ? sig.slice(0, m.index) : '';
        if (m && !CONTROL.test(m[1]) && !/(?:[=.\]]|->)\s*$/.test(before)) {
            // The owner: an explicit Type:: qualifier, else the innermost enclosing type or named namespace.
            const owner = before.match(/([A-Za-z_]\w*)\s*(?:<[^<>]*>)?\s*::\s*$/);
            let scope = null;
            for (let k = stack.length - 1; k >= 0 && !scope; --k) if (stack[k].kind === 'type' || (stack[k].kind === 'ns' && stack[k].name)) scope = stack[k];
            return { kind: 'fn', name: m[1].replace(/^~/, ''), cls: owner ? owner[1] : (scope ? scope.name : null) };
        }
        return { kind: 'block' };  // namespace, control statement, lambda, initializer list
    };
    const lines = [];
    const stack = [];
    let head = '';
    let headStart = 0;
    let comment = false;
    let ok = true;
    text.split(/\r?\n/).forEach((line, i) => {
        const fn = inner(stack, 'fn');
        const type = inner(stack, 'type');
        const l = { fn: fn ? fn.name : null, cls: fn ? fn.cls : null, type: type ? type.name : null, code: '' };
        lines.push(l);
        if (!comment && /^\s*#/.test(line)) { l.code = line.trim(); return; }
        let str = null;
        for (let j = 0; j < line.length; ++j) {
            const c = line[j];
            if (comment) { if (c === '*' && line[j + 1] === '/') { comment = false; ++j; } continue; }
            if (str) { if (c === '\\') ++j; else if (c === str) { str = null; l.code += c; } continue; }
            if (c === '/' && line[j + 1] === '/') break;
            if (c === '/' && line[j + 1] === '*') { comment = true; ++j; continue; }
            l.code += c;
            if (c === '"' || c === "'") { str = c; continue; }
            if (c === '{') {
                const s = scopeOf(head, stack);
                stack.push(s);
                if (s.kind === 'fn' || s.kind === 'type') for (let k = headStart; k <= i; ++k) lines[k][s.kind] = s.name;
                if (s.kind === 'fn') for (let k = headStart; k <= i; ++k) lines[k].cls = s.cls;
                if (/\S/.test(head)) for (let k = headStart; k <= i; ++k) lines[k].stmt = head.replace(/\s+/g, ' ').trim();
                head = '';
            } else if (c === '}') {
                if (!stack.pop()) ok = false;
                head = '';
            } else if (c === ';') {
                // Every line of a multi-line statement carries the whole statement ("using T =" / "std::array<...>;").
                if (/\S/.test(head)) for (let k = headStart; k <= i; ++k) lines[k].stmt = head.replace(/\s+/g, ' ').trim();
                head = '';
            } else {
                if (!/\S/.test(head) && /\S/.test(c)) headStart = i;
                head += c;
            }
        }
        head += ' ';
        l.code = l.code.trim();
    });
    return { ok: ok && stack.length === 0 && !comment, lines };
}

// What a scope-level line declares: { kind: 'fn' | 'type' | 'id', name }, or null.
function declaredName(code) {
    let m = code.match(/^(?:typedef\s+)?(?:struct|class|union|enum(?:\s+class|\s+struct)?)\s+(?:alignas\([^)]*\)\s+)?([A-Za-z_]\w*)/);
    if (m) return { kind: 'type', name: m[1] };
    if ((m = code.match(/^using\s+([A-Za-z_]\w*)\s*=/))) return { kind: 'type', name: m[1] };
    let c = code;
    for (let k = 0; k < 4; ++k) c = c.replace(/<[^<>]*>/g, '');  // template arguments
    const paren = c.indexOf('(');
    const assign = c.search(/[={]/);
    if (paren > 0 && (assign < 0 || paren < assign)) {
        m = c.slice(0, paren).match(/(~?[A-Za-z_]\w*)\s*$/);
        return m && !CONTROL.test(m[1]) ? { kind: 'fn', name: m[1].replace(/^~/, '') } : null;
    }
    m = c.match(/([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)?(?:=|\{|;|,|$)/);
    return m ? { kind: 'id', name: m[1] } : null;
}

// A source tree: commit `ref`, the working tree (ref null), or an in-memory { path: text } map (the self-test).
const trees = new Map();
function treeAt(ref, mem = null) {
    if (!mem && trees.has(ref)) return trees.get(ref);
    const texts = new Map();
    const scopes = new Map();
    const lists = new Map();
    const t = {
        text: (f) => { if (!texts.has(f)) texts.set(f, mem ? (mem[f] ?? '') : fileAt(ref, f)); return texts.get(f); },
        scopes: (f) => { if (!scopes.has(f)) scopes.set(f, cxxScopes(t.text(f))); return scopes.get(f); },
        list: (dir) => {
            if (!lists.has(dir)) {
                lists.set(dir, mem ? Object.keys(mem).filter((f) => f.startsWith(dir))
                    : ref ? gitText(['ls-tree', '-r', '--name-only', ref, '--', dir]).split(/\r?\n/).filter((f) => SRC.test(f))
                        : [...graph().text.keys()].filter((f) => f.startsWith(dir)));
            }
            return lists.get(dir);
        },
        paths: new Map(),
    };
    if (!mem) trees.set(ref, t);
    return t;
}

// The state path of one tree's plugins/<p>/src: line(l) -> [onPath, why] for one line from tree.scopes().
function statePath(tree, srcDir) {
    if (tree.paths.has(srcDir)) return tree.paths.get(srcDir);
    const files = tree.list(srcDir);
    const exempt = (f) => TIMING_EXEMPT.some(([re]) => re.test(f));
    const memo = new Map();
    // In-progress names read as "not on the path": a cycle can only make the verdict stricter.
    const judge = (key, fn) => { if (!memo.has(key)) { memo.set(key, false); memo.set(key, fn()); } return memo.get(key); };
    // Every use of `name` outside comments; in an exempt file only a call counts for a function (`asCall`).
    const occurrences = (name, asCall) => judge(`occ:${name}:${asCall}`, () => {
        const re = new RegExp(`\\b${name}\\b`);
        const exemptRe = asCall ? new RegExp(`\\b${name}\\s*\\(`) : re;
        const out = [];
        for (const f of files) {
            if (!re.test(tree.text(f))) continue;
            if (exempt(f)) { if (tree.scopes(f).lines.some((l) => exemptRe.test(l.code))) out.push({ exempt: true }); continue; }
            const sc = tree.scopes(f);
            if (!sc.ok) { out.push({ doubt: true }); continue; }
            for (const l of sc.lines) if (re.test(l.code)) out.push(l);
        }
        return out;
    });
    const decl = (d) => (d.kind === 'fn' ? isFn(d.name) : d.kind === 'type' ? isType(d.name) : isId(d.name));
    // One use of `name` is on the state path.
    const onPath = (o, name) => {
        if (o.exempt) return true;
        if (o.doubt) return false;
        if (o.fn) return o.fn === name || isFn(o.fn);
        const d = declaredName(o.code);
        if (d && d.name === name) return true;  // the declaration itself
        if (d) return decl(d);
        return o.type ? o.type === name || isType(o.type) : false;
    };
    // A function is on the state path when it is an entry point, or is called, and only from the state path.
    const isFn = (name) => !AUDIO_ENTRY.test(name) && (STATE_ENTRY.test(name) || judge(`fn:${name}`, () => {
        const calls = occurrences(name, true).filter((o) => o.exempt || o.doubt || (o.fn ? o.fn !== name : (declaredName(o.code) || {}).name !== name));
        return calls.length > 0 && calls.every((o) => onPath(o, name));
    }));
    const isType = (name) => judge(`type:${name}`, () => occurrences(name, false).every((o) => onPath(o, name)));
    const isId = (name) => judge(`id:${name}`, () => occurrences(name, false).every((o) => onPath(o, name)));
    const line = (l) => {
        const c = l.code;
        if (!c || /^#/.test(c) || /^static_assert\b/.test(c)) return [true, ''];
        if (l.fn) return [isFn(l.fn), `in ${l.fn}`];
        if (/^(?:public|private|protected)\s*:$|^namespace\b|^extern "C"|^\}[\s;]*$|^using namespace\b|^template\s*</.test(c)) return [true, ''];
        const d = declaredName(l.stmt || c);
        if (l.type && (!d || d.kind === 'id') && isType(l.type)) return [true, `type ${l.type}`];
        if (d) return [decl(d), `${d.kind === 'fn' ? 'declaration of' : d.kind === 'type' ? 'type' : 'variable'} ${d.name}`];
        return [false, `an unplaced line "${c.slice(0, 40)}"`];
    };
    const p = { line };
    tree.paths.set(srcDir, p);
    return p;
}

// { timing, reason } for a changed plugin source, from its -U0 diff between oldTree and newTree.
function classifyCxxChange(file, oldTree, newTree, diffText) {
    const srcDir = file.match(/^plugins\/[^/]+\/src\//)[0];
    const sides = { old: [oldTree.scopes(file), statePath(oldTree, srcDir)], new: [newTree.scopes(file), statePath(newTree, srcDir)] };
    if (!sides.old[0].ok || !sides.new[0].ok) return { timing: true, reason: 'its braces do not balance (parse doubt)' };
    const off = new Set();
    const on = new Set();
    for (const m of diffText.matchAll(/^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@/gm)) {
        for (const [side, start, count] of [['old', +m[1], m[2] === undefined ? 1 : +m[2]], ['new', +m[3], m[4] === undefined ? 1 : +m[4]]]) {
            for (let k = 0; k < count; ++k) {
                const l = sides[side][0].lines[start + k - 1];
                if (!l) { off.add('a changed line outside the parsed text'); continue; }
                // A REMOVED declaration outside any function changes no generated code by itself: whatever used it
                // changed too, and those lines are judged on their own.
                if (side === 'old' && !l.fn) { on.add(''); continue; }
                const [ok, why] = sides[side][1].line(l);
                (ok ? on : off).add(why);
            }
        }
    }
    on.delete('');
    if (off.size) return { timing: true, reason: [...off].slice(0, 4).join('; ') + (off.size > 4 ? `; +${off.size - 4} more` : '') };
    return { timing: false, reason: `state path only${on.size ? `: ${[...on].slice(0, 4).join(', ')}${on.size > 4 ? ', ...' : ''}` : ''}` };
}

// { timing, reason } for a changed CMake file's changed lines ([{ text }]): only a compile / link configuration line
// can change what a timing case measures; test registrations and source lists cannot.
function cmakeTimingVerdict(lines) {
    const config = lines.filter((l) => BUILD_CONFIG.test(l.text));
    return config.length
        ? { timing: true, reason: `CMake compile / link configuration: ${config[0].text.slice(0, 60)}` }
        : { timing: false, reason: 'CMake source lists / test registrations only' };
}

// { timing, reason } for one changed file: does it seed the timing reach? `read` gives a test file's text (the
// self-test passes one).
function timingVerdict(file, base, head, read = (f) => fileAt(head, f)) {
    const exempt = TIMING_EXEMPT.find(([re]) => re.test(file));
    if (exempt) return { timing: false, reason: exempt[1] };
    if (CMAKE_FILE.test(file)) return cmakeTimingVerdict(cmakeChanges(file, base, head).lines);
    if (TEST_PATH.test(file) && SRC.test(file)) {
        return /\.(cpp|cc|cxx)$/i.test(file) && TIMING_TAG.test(read(file))
            ? { timing: true, reason: 'a timing TU' } : { timing: false, reason: 'a test file, not a timing TU' };
    }
    if (/^plugins\/[^/]+\/src\//.test(file) && SRC.test(file)) {
        let diff = gitText(['diff', '-U0', '--no-ext-diff', '--no-textconv', base, ...(head ? [head] : []), '--', file]);
        if (!diff.trim()) diff = `@@ -0,0 +1,${fileAt(head, file).split(/\r?\n/).length} @@\n`;  // untracked: all added
        return classifyCxxChange(file, treeAt(base), treeAt(head), diff);
    }
    return { timing: true, reason: 'not a kind known to stay off the audio path' };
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

// ---- Self-test (node tools/affected-tests.js --self-test) ---------------------------------------------------------

// One unified -U0 hunk for two texts that differ in one contiguous run of lines (the self-test's synthetic edits).
function oneHunkDiff(oldText, newText) {
    const a = oldText.split('\n');
    const b = newText.split('\n');
    let p = 0;
    while (p < a.length && p < b.length && a[p] === b[p]) ++p;
    let s = 0;
    while (s < a.length - p && s < b.length - p && a[a.length - 1 - s] === b[b.length - 1 - s]) ++s;
    return `@@ -${p + 1},${a.length - p - s} +${p + 1},${b.length - p - s} @@\n`;
}

function selfTest() {
    let failed = 0;
    let n = 0;
    const check = (ok, what) => { ++n; if (!ok) { ++failed; console.log(`FAIL ${what}`); } };
    const attempt = (what, fn) => { try { fn(); } catch (e) { ++n; ++failed; console.log(`FAIL ${what}: ${e.message}`); } };
    const timingTUs = (plugin) => [...graph().text]
        .filter(([f, s]) => f.startsWith(`plugins/${plugin}/tests/`) && /\.(cpp|cc|cxx)$/i.test(f) && TIMING_TAG.test(s)).map(([f]) => f);

    // (a) This branch's state-path work (main's merge-base .. lane B's tip 0a99aac7, which carries Profundum T9.7 and
    // the Vorago defaults): no Profundum timing case is reached. Vorago is reached, by its processParameterChanges
    // rewrite (an audio-path change, b64dfa7e).
    const A_BASE = '9761125ecece4df735acb969f5578c0c0eb1b3a4';
    const A_HEAD = '0a99aac7';
    if (gitText(['cat-file', '-t', A_BASE]).trim() === 'commit' && gitText(['cat-file', '-t', A_HEAD]).trim() === 'commit') {
        attempt('(a)', () => {
            const r = reach(A_BASE, null, { timing: true, head: A_HEAD });
            const profundum = r.reached ? timingTUs('profundum').filter((f) => r.reached.has(f)) : ['build-wide'];
            console.log(`(a) Profundum timing TUs reached: ${profundum.length}${profundum.length ? ` (${profundum.slice(0, 4).join(', ')})` : ''}`);
            check(profundum.length === 0, '(a) a Profundum timing TU is reached by state-path work');
            const v = (r.verdicts || []).find((x) => x.file === 'plugins/vorago/src/processor/processor.cpp');
            check(v && v.timing && /processParameterChanges/.test(v.reason), `(a) Vorago processor.cpp: ${v && v.reason}`);
            check(r.reached && r.reached.has('plugins/vorago/tests/integration/processor_cpu_test.cpp'), '(a) Vorago processor_cpu_test not reached');
        });
    } else {
        console.log('(a) skipped: commits 9761125e / 0a99aac7 not in this clone');
    }

    // (b) A DSP header change still reaches the plugin's timing cases.
    attempt('(b) dsp', () => {
        const r = reach('HEAD', ['dsp/include/krate/dsp/systems/profundum_engine.h'], { timing: true });
        check(r.reached.has('plugins/profundum/tests/integration/processor_cpu_test.cpp'), '(b) a dsp/include change does not reach processor_cpu_test');
    });
    // (c) A changed timing TU reaches its own cases; a changed non-timing test TU reaches none.
    attempt('(c)', () => {
        const perf = 'plugins/profundum/tests/integration/processor_cpu_test.cpp';
        check(reach('HEAD', [perf], { timing: true }).reached.has(perf), '(c) a changed timing TU does not reach itself');
        const r = reach('HEAD', ['plugins/profundum/tests/unit/state_v3_test.cpp'], { timing: true });
        check(timingTUs('profundum').every((f) => !r.reached.has(f)), '(c) a non-timing test TU reaches a timing TU');
    });

    // (d) The Krate Demo fixture (apps/krate-demo/fixture-plugin) is scanned and is its own code area (FR-079, plan
    // PD6): a fixture change reaches krate_demo_fixture_tests, and a fixture header never matches a product TU's
    // include of the same tail ("src/fixture_snapshot.h", "controller/controller.h"). apps/krate-demo/probes stays out.
    const FIX = 'apps/krate-demo/fixture-plugin';
    attempt('(d) the fixture is scanned', () => {
        const files = graph().files;
        check(files.includes(`${FIX}/src/fixture_provider.cpp`), '(d) the fixture sources are not scanned');
        check(!files.some((f) => f.startsWith('apps/krate-demo/probes/')), '(d) apps/krate-demo/probes is scanned');
    });
    const FIXTURE_TREE = {
        [`${FIX}/src/fixture_provider.h`]: '#pragma once\n',
        [`${FIX}/src/fixture_provider.cpp`]: '#include "fixture_provider.h"\n',
        [`${FIX}/src/fixture_snapshot.h`]: '#pragma once\n',
        // The worst case PD6 guards against: a fixture header whose path tail a product TU includes.
        [`${FIX}/src/controller/controller.h`]: '#include "fixture_snapshot.h"\n',
        [`${FIX}/tests/fixture_state_test.cpp`]: '#include "fixture_provider.h"\n#include "fixture_snapshot.h"\n#include "presentation/presentation_contract.h"\n',
        'plugins/shared/src/presentation/presentation_contract.h': '#pragma once\n',
        'plugins/p/src/fixture_snapshot.h': '#pragma once\n',
        'plugins/p/src/controller/controller.h': '#pragma once\n',
        'plugins/p/tests/snapshot_test.cpp': '#include "src/fixture_snapshot.h"\n',
        'plugins/p/tests/controller_test.cpp': '#include "controller/controller.h"\n',
    };
    const fixtureGraph = includeGraph(Object.keys(FIXTURE_TREE), (f) => FIXTURE_TREE[f]);
    attempt('(d) fixture reach', () => {
        const suites = (changed) => new Set([...reach('HEAD', changed, { graph: fixtureGraph }).reached].map(suiteOf).filter(Boolean));
        const s = suites([`${FIX}/src/fixture_provider.cpp`]);
        check(s.has('krate_demo_fixture_tests'), `(d) a fixture source change does not reach krate_demo_fixture_tests (${[...s].join(', ') || 'no suite'})`);
        const r = reach('HEAD', [`${FIX}/src/fixture_snapshot.h`], { graph: fixtureGraph }).reached;
        check(r.has(`${FIX}/tests/fixture_state_test.cpp`), '(d) a fixture header change does not reach the fixture test TU');
        check(!r.has('plugins/p/tests/snapshot_test.cpp'), '(d) a fixture header reaches a product TU including another "src/fixture_snapshot.h"');
        check(!r.has('plugins/p/tests/controller_test.cpp'), '(d) a fixture header reaches a product TU including "controller/controller.h"');
        const shared = reach('HEAD', ['plugins/shared/src/presentation/presentation_contract.h'], { graph: fixtureGraph }).reached;
        check(shared.has(`${FIX}/tests/fixture_state_test.cpp`), '(d) a shared presentation header change does not reach the fixture test TU');
    });
    attempt('(d) fixture timing TU', () => {
        const v = timingVerdict(`${FIX}/tests/fixture_timing_test.cpp`, 'HEAD', null,
            () => 'TEST_CASE("Fixture presentation timing", "[fixture][performance]") {}\n');
        check(v.timing === true, `(d) a fixture [performance] TU: timing ${v.timing}, want true (${v.reason})`);
    });

    // (e) The Krate Demo host (apps/krate-demo/host) is scanned and is its own code area (FR-132, FR-134, plan PD13):
    // a host change reaches krate_demo_host_tests, a fixture test header reaches both suites (host tests may include
    // the fixture, one way), and a host header never matches a product TU's or a fixture source's include.
    const HOST = 'apps/krate-demo/host';
    attempt('(e) the host is scanned', () => {
        const files = graph().files;
        check(files.includes(`${HOST}/src/protocol.cpp`), '(e) the host sources are not scanned');
        check(!files.some((f) => f.startsWith('apps/krate-demo/probes/')), '(e) apps/krate-demo/probes is scanned');
    });
    const HOST_TREE = {
        [`${HOST}/src/x.h`]: '#pragma once\n',
        [`${HOST}/src/x.cpp`]: '#include "x.h"\n',
        [`${HOST}/tests/x_test.cpp`]: '#include "x.h"\n#include "fixture_test_support.h"\n',
        [`${HOST}/tests/pacing_test.cpp`]: '#include "x.h"\nTEST_CASE("Host pacing", "[host][performance]") {}\n',
        [`${FIX}/tests/fixture_test_support.h`]: '#pragma once\n',
        [`${FIX}/tests/fixture_voice_test.cpp`]: '#include "fixture_test_support.h"\n',
        // One way: a fixture source including the tail of a host header never resolves into the host.
        [`${FIX}/src/f.h`]: '#include "x.h"\n',
        // A product TU including the same tail never resolves into the host.
        'plugins/p/tests/x_user_test.cpp': '#include "src/x.h"\n',
        'apps/krate-demo/probes/host-spike/src/y.cpp': '#include "x.h"\n',
    };
    const hostScanned = Object.keys(HOST_TREE).filter((f) => SCAN_ROOTS.some((r) => f.startsWith(`${r}/`)));
    attempt('(e) host tree scan roots', () => {
        check(hostScanned.includes(`${HOST}/src/x.cpp`) && hostScanned.includes(`${HOST}/tests/x_test.cpp`), '(e) a host file is outside SCAN_ROOTS');
        check(!hostScanned.some((f) => f.startsWith('apps/krate-demo/probes/')), '(e) a probe file is inside SCAN_ROOTS');
    });
    // The area rules are judged on every non-probe file, whatever SCAN_ROOTS holds.
    const hostGraph = includeGraph(Object.keys(HOST_TREE).filter((f) => !f.startsWith('apps/krate-demo/probes/')), (f) => HOST_TREE[f]);
    attempt('(e) host reach', () => {
        const suites = (changed) => new Set([...reach('HEAD', changed, { graph: hostGraph }).reached].map(suiteOf).filter(Boolean));
        const sx = suites([`${HOST}/src/x.h`]);
        check(sx.has('krate_demo_host_tests'), `(e) a host header change does not reach krate_demo_host_tests (${[...sx].join(', ') || 'no suite'})`);
        const sf = suites([`${FIX}/tests/fixture_test_support.h`]);
        check(sf.has('krate_demo_host_tests') && sf.has('krate_demo_fixture_tests'),
            `(e) a fixture test header does not reach both krate_demo_fixture_tests and krate_demo_host_tests (${[...sf].join(', ') || 'no suite'})`);
        const r = reach('HEAD', [`${HOST}/src/x.h`], { graph: hostGraph }).reached;
        check(!r.has(`${FIX}/src/f.h`), '(e) a fixture source resolves an include into the host');
        check(!r.has('plugins/p/tests/x_user_test.cpp'), '(e) a host header reaches a product TU including "src/x.h"');
    });
    attempt('(e) host timing TU', () => {
        const v = timingVerdict(`${HOST}/tests/pacing_test.cpp`, 'HEAD', null, (f) => HOST_TREE[f]);
        check(v.timing === true, `(e) a host [performance] TU: timing ${v.timing}, want true (${v.reason})`);
        const r = reach('HEAD', [`${HOST}/src/x.cpp`], { timing: true, graph: hostGraph }).reached;
        check(r.has(`${HOST}/tests/pacing_test.cpp`), '(e) a host source change does not reach the host timing TU');
    });

    // (b) Synthetic hunks in a plugin source: which changed lines are on the state path.
    const FILE = 'plugins/x/src/processor/processor.cpp';
    const BASE = [
        '#include <cstdint>',                                   // 1
        'namespace X {',                                        // 2
        'struct NoteState {',                                   // 3
        '    int legato{0};',                                   // 4
        '};',                                                   // 5
        'int helperOnlyFromSetState(int v) { return v + 1; }',  // 6
        'int sharedHelper(int v) {',                            // 7
        '    return v * 2;',                                    // 8
        '}',                                                    // 9
        'class Processor {',                                    // 10
        'public:',                                              // 11
        '    int process(int x);',                              // 12
        '    int setState(int x);',                             // 13
        '    int getState();',                                  // 14
        'private:',                                             // 15
        '    int gain_ = 1;',                                   // 16
        '};',                                                   // 17
        'int Processor::process(int x) {',                      // 18
        '    return sharedHelper(onlyFromProcess(x)) * gain_ * gScale;',  // 19
        '}',                                                    // 20
        'int Processor::setState(int x) {',                     // 21
        '    NoteState s;',                                     // 22
        '    s.legato = helperOnlyFromSetState(x);',            // 23
        '    gain_ = sharedHelper(s.legato);',                  // 24
        '    return 0;',                                        // 25
        '}',                                                    // 26
        'int gScale = 2;',                                      // 27
        '// between',                                           // 28
        'int Processor::getState() { return 1; }',              // 29
        '}  // namespace X',                                    // 30
        'int onlyFromProcess(int v) {',                         // 31
        '    return v - 1;',                                    // 32
        '}',                                                    // 33
    ];
    // An exempt file that only MENTIONS process / onlyFromProcess in comments: no call, so it proves nothing.
    const CONTROLLER = { 'plugins/x/src/controller/controller.cpp': '// Processor::process() and onlyFromProcess() run per block\n' };
    const edit = (line, text) => BASE.map((l, i) => (i === line - 1 ? text : l));
    const insert = (after, text) => [...BASE.slice(0, after), text, ...BASE.slice(after)];
    const cases = [
        ['a line in setState', edit(23, '    s.legato = helperOnlyFromSetState(x) + 1;'), false],
        ['a line in process', edit(19, '    return sharedHelper(onlyFromProcess(x)) * gain_ * gScale + 1;'), true],
        ['a helper called only from process (a controller comment names it)', edit(32, '    return v - 2;'), true],
        ['a helper called only from setState', edit(6, 'int helperOnlyFromSetState(int v) { return v + 2; }'), false],
        ['a helper called from setState and process', edit(8, '    return v * 3;'), true],
        ['a member of a type used only by setState', edit(4, '    int legato{1};'), false],
        ['a class member process reads', edit(16, '    int gain_ = 2;'), true],
        ['a class-member declaration of setState', edit(13, '    int setState(int y);'), false],
        ['a global between two functions that process reads', edit(27, 'int gScale = 3;'), true],
        ['a comment between two functions', edit(28, '// between setState and getState'), false],
        ['an #include', insert(1, '#include <cmath>'), false],
        ['unbalanced braces (parse doubt)', edit(23, '    if (x) {'), true],
    ];
    // A removed two-line type alias at namespace scope: neither its name nor its continuation ("std::array<...>;", once
    // read as a variable named "array" that process uses) seeds timing. Lane B, main..f072be35, Seraphis.
    const ALIASED = [...BASE.slice(0, 2), 'using Table =', '    std::array<int, 4>;', ...BASE.slice(2)];
    ALIASED[18 + 2] = '    std::array<int, 4> scratch{}; return sharedHelper(onlyFromProcess(x)) * gain_ * gScale + scratch[0];';  // line 19, in process
    attempt('(b) a removed two-line alias', () => {
        const oldText = ALIASED.join('\n');
        const newText = ALIASED.filter((_, i) => i !== 2 && i !== 3).join('\n');
        const v = classifyCxxChange(FILE, treeAt(null, { ...CONTROLLER, [FILE]: oldText }), treeAt(null, { ...CONTROLLER, [FILE]: newText }),
            oneHunkDiff(oldText, newText));
        check(v.timing === false, `(b) a removed two-line alias: timing ${v.timing}, want false (${v.reason})`);
    });
    // A test CMakeLists change that only registers tests or lists sources seeds no timing; a compile option does.
    const cmakeCases = [
        [['unit/component_state_paths_test.cpp   # T9.5', 'integration/preset_state_paths_test.cpp'], false],
        [['target_compile_options(seraphis_tests PRIVATE -O3)'], true],
    ];
    for (const [texts, want] of cmakeCases) {
        attempt(`(b) CMake ${texts[0]}`, () => {
            const v = cmakeTimingVerdict(texts.map((text) => ({ text, cmd: null })));
            check(v.timing === want, `(b) CMake "${texts[0]}": timing ${v.timing}, want ${want} (${v.reason})`);
        });
    }
    for (const [what, lines, want] of cases) {
        attempt(`(b) ${what}`, () => {
            const oldText = BASE.join('\n');
            const newText = lines.join('\n');
            const v = classifyCxxChange(FILE, treeAt(null, { ...CONTROLLER, [FILE]: oldText }), treeAt(null, { ...CONTROLLER, [FILE]: newText }),
                oneHunkDiff(oldText, newText));
            check(v.timing === want, `(b) ${what}: timing ${v.timing}, want ${want} (${v.reason})`);
        });
    }
    console.log(failed ? `affected-tests self-test: ${failed} of ${n} FAILED` : `affected-tests self-test: ${n} checks OK`);
    return failed;
}

module.exports = { changedFiles, reach, suiteOf, listCases, isAffected, dataTokens, cxxScopes, graph, ROOT };

if (require.main === module) {
    const argv = process.argv.slice(2);
    if (argv.includes('--self-test')) process.exit(selfTest() ? 1 : 0);
    const i = argv.indexOf('--base');
    const base = i >= 0 ? argv[i + 1] : 'HEAD';
    const timing = argv.includes('--timing');
    const r = reach(base, null, { timing });
    console.log(`changed since ${base}: ${r.changed.length} file(s)`);
    if (timing) for (const v of r.verdicts) console.log(`  ${v.file}: timing: ${v.timing ? 'yes' : 'no'} (${v.reason})`);
    else for (const f of r.changed) console.log(`  ${f}`);
    if (r.buildWide) { console.log(`build-wide change (${r.buildWide}): every test case is affected`); process.exit(0); }
    const tus = [...r.reached].filter((f) => /(^|\/)tests\//.test(f) && /\.(cpp|cc|cxx)$/i.test(f)).sort();
    console.log(`test TUs in reach: ${tus.length}`);
    for (const t of tus) console.log(`  ${t}`);
    const suites = [...new Set(tus.map(suiteOf).filter(Boolean))].sort();
    console.log(`suites in reach: ${suites.length ? suites.join(', ') : 'none'}`);
}
