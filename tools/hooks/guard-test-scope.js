#!/usr/bin/env node
// ==============================================================================
// guard-test-scope.js  —  PreToolUse hook (Bash, PowerShell)
// ==============================================================================
// Test runs cover only what the change can reach. tools/run-gate.js and tools/run-cpu-tests.js do that by default
// (--scope affected, tools/affected-tests.js). This hook blocks the commands that run whole suites unless the line
// says why with a "# gate-all-ok: <reason>" comment (valid in bash and PowerShell):
//   - run-gate.js / run-cpu-tests.js with --scope all
//   - node tools/run-close-lanes.js (it always runs whole suites; --dry-run passes)
//   - ctest without a selection (-R / --tests-regex / -L / --label-regex / -N / --show-only)
// The CI twin for workflow text is tools/lint-test-scope.js (same matcher).
//
// WHY: a close-out gate over nine suites ran 6 h on code the change never touched (2026-11-23); the rule was in
// CLAUDE.md and memory and still was not followed. The user asked for a mechanical check.
//
// SECOND RULE, NO OVERRIDE TOKEN: a heavy run ([long] cases, whole suites, timing suites) is blocked outright when
// the change set holds no executable line. The change set is the working tree against HEAD (untracked files
// included); when the tree is clean, the commits from the newest one the compiler sees up to HEAD (docs and comment
// commits on top included, see changeSet); a command with --base <ref> is judged on the
// working tree against <ref> instead. "No executable line" = every changed file is a
// doc / spec / workflow text file, or a C/C++ file whose diff changes only comments, blank lines, static_asserts and
// #include lines. "# gate-all-ok" does NOT pass this rule; only the user can, by starting Claude Code with
// KRATE_ALLOW_HEAVY_TESTS=1 in its environment.
// THIRD RULE, same override: when the change set changes no production line (only files under a tests/ or test/
// directory, plus docs), a whole-suite run (--scope all, run-close-lanes.js, unselected ctest) is blocked: the
// default --scope affected already covers every changed test TU, and an untouched case cannot change its verdict.
// WHY: T6.7 (Membrum audit, comments and two static_asserts) ran the full membrum gate with [long] for 40+ minutes
// (2026-11-28); the workflow line carried its own gate-all-ok reason, so the first rule let it through. The user
// asked for a mechanical check.
// FOURTH RULE, same override: when the change set changes nothing the compiler sees (only comments, blank lines and
// doc / spec / workflow text), EVERY build, configure, kit generator, render, pluginval and test run is blocked. The
// one exception: a test run when a changed doc file is read by a test (its name appears under a tests/ directory),
// e.g. a MANUAL.md edit checked by test_docs_match_engine.cpp; its build is still blocked (the exe needs none).
// The second exception (user, 2026-12-26): a command whose only test runs are "node --test" on named
// specs/**/*.test.mjs files, when an .mjs file under specs/ changed. Those evidence scripts are code, although specs/
// counts as doc, and Krate Demo's Phase 17 could not run the tests of the helper scripts it had just written.
// A static_assert / #include change may build (only a compiler can check it) but runs no heavy test.
// A docs-only commit on top of a code commit: a clean tree's change set reaches back to that code commit, and a build
// is blocked only when every target it names already has an output newer than that commit (it would rebuild nothing).
// A build dir last built from some other commit: put "# change-base: <ref>" on the line; the change set is then the
// working tree against <ref>, and still needs a line the compiler sees.
// WHY: after a comment-only edit to tools/membrum_preset_generator.cpp I planned to regenerate every kit "to confirm
// byte-identical output" (2026-11-28). A comment cannot change what a compiler or generator produces. The user
// asked for a mechanical check that blocks any build or test on a comment-only change.
//
// Reads the PreToolUse JSON envelope on stdin; exit 2 blocks. Fail-open on any parse problem.
//   node tools/hooks/guard-test-scope.js --self-test
// ==============================================================================
'use strict';

const { execFileSync } = require('child_process');
const fs = require('fs');
const path = require('path');

const REASON = /gate-all-ok:\s*\S/;
const RULES = [
    { re: /run-gate\.js\b.*--scope[\s=]+all\b/, what: 'run-gate.js --scope all' },
    { re: /run-cpu-tests\.js\b.*--scope[\s=]+all\b/, what: 'run-cpu-tests.js --scope all' },
    { re: /\bnode\s+\S*run-close-lanes\.js\b(?!.*--dry-run)/, what: 'run-close-lanes.js (whole suites)' },
    {
        re: /(^|[\s"'`/\\])ctest(?:\.exe)?["']?\s+-/,
        unless: /\s(-R|--tests-regex|-L|--label-regex|-N|--show-only)\b/,
        what: 'ctest without a test selection',
    },
];

// The first rule a line breaks, or null.
function violation(line) {
    if (typeof line !== 'string' || REASON.test(line)) return null;
    for (const r of RULES) if (r.re.test(line) && !(r.unless && r.unless.test(line))) return r.what;
    return null;
}
function blocks(cmd) {
    if (typeof cmd !== 'string') return null;
    for (const line of cmd.split(/\r?\n/)) { const v = violation(line); if (v) return v; }
    return null;
}

const MESSAGE = (what) => `BLOCKED by tools/hooks/guard-test-scope.js: ${what} runs whole test suites, and the line gives no reason.
Test runs cover only the code the change reaches: tools/run-gate.js and tools/run-cpu-tests.js do that by default
(--scope affected; tools/affected-tests.js shows the reach). Drop --scope all / use run-gate.js instead.
Measure a committed change with --base <ref> (main, the last release tag), not with a whole-suite run.
A whole-suite run that is really needed (an audit's measurement lane, a release gate the user asked for) carries
its reason on the same line:
  node tools/run-gate.js --scope all --filter '...' ruinae_tests   # gate-all-ok: ruinae audit measurement lane`;

// ---- Second rule: heavy runs on a change set with no executable line ----------------------------------------------

// What heavy thing a line runs, or null. Heavy = whole suites, [long] cases, or timing suites.
function heavyRun(line) {
    if (typeof line !== 'string') return null;
    if (/run-gate\.js\b/.test(line)) {
        if (/--scope[\s=]+all\b/.test(line)) return 'run-gate.js --scope all (whole suites)';
        const m = line.match(/--filter[\s=]+(?:'([^']*)'|"([^"]*)"|(\S+))/);
        const filter = m ? (m[1] ?? m[2] ?? m[3]) : '';
        if (!/~\[long\]/.test(filter)) return `run-gate.js with a filter that keeps [long] cases (${filter || 'no filter'})`;
        return null;
    }
    if (/\bnode\s+\S*run-close-lanes\.js\b(?!.*--dry-run)/.test(line)) return 'run-close-lanes.js (whole suites)';
    if (/\bnode\s+\S*run-cpu-tests\.js\b/.test(line)) return 'run-cpu-tests.js (timing suites)';
    if (/\w_tests(?:\.exe)?["']?\s.*(?<!~)\[long\]/.test(line)) return 'a test executable run on [long] cases';
    if (/(^|[\s"'`/\\])ctest(?:\.exe)?["']?\s+-/.test(line) && !/\s(-R|--tests-regex|-L|--label-regex|-N|--show-only)\b/.test(line))
        return 'ctest without a test selection';
    return null;
}

const DOC_EXT = /\.(md|txt|html?|dot|svg|png|jpe?g|gif|css|tsv|csv|log)$/i;
const CXX_EXT = /\.(h|hh|hpp|hxx|inl|c|cc|cpp|cxx)$/i;
const DOC_DIR = /^(specs\/|\.claude\/|\.specify\/)/;
const DOC_FILE = /(^|\/)(LANE-[AB]-HANDOFF\.md|CLAUDE\.md|README\.md|MANUAL\.md|CHANGELOG\.md)$/;
// A CMake file is never a doc, although CMakeLists.txt ends in .txt: a source-list edit changes what is compiled.
const CMAKE_FILE = /(^|\/)CMakeLists\.txt$|\.cmake$|(^|\/)CMakePresets\.json$/;

// True for a doc / spec / workflow text file (nothing a compiler or a build reads).
function isDocFile(f) {
    return !CMAKE_FILE.test(f) && (DOC_DIR.test(f) || DOC_FILE.test(f) || DOC_EXT.test(f));
}

// 0 when a unified diff of a CMake file changes only comments and blank lines, else 2 (a build reads it).
function cmakeDiffLevel(diffText) {
    const code = (l) => {
        let quoted = false;
        for (let i = 0; i < l.length; ++i) {
            if (l[i] === '\\') ++i;
            else if (l[i] === '"') quoted = !quoted;
            else if (l[i] === '#' && !quoted) return l.slice(0, i).trim();
        }
        return l.trim();
    };
    const minus = [], plus = [];
    for (const l of diffText.split(/\r?\n/)) {
        if (l.startsWith('---') || l.startsWith('+++')) continue;
        if (l.startsWith('-')) minus.push(code(l.slice(1)));
        else if (l.startsWith('+')) plus.push(code(l.slice(1)));
    }
    const a = minus.filter(Boolean).sort();
    const b = plus.filter(Boolean).sort();
    return a.length !== b.length || a.some((x, i) => x !== b[i]) ? 2 : 0;
}

// Code part of a C/C++ line: comments and whitespace removed. A "//" counts as a comment only outside quotes.
function codePart(line) {
    let inStr = null;
    for (let i = 0; i < line.length; i++) {
        const c = line[i];
        if (inStr) {
            if (c === '\\') i++;
            else if (c === inStr) inStr = null;
        } else if (c === '"' || c === "'") inStr = c;
        else if (c === '/' && line[i + 1] === '/') { line = line.slice(0, i); break; }
    }
    const t = line.trim();
    if (t === '' || t.startsWith('/*') || t.startsWith('*/')) return '';
    // A block-comment continuation line (" * text"); "*p = x;" / "*out++ = y;" are code. Unsure = code (fail open).
    if (t.startsWith('*') && !/^\*+\s*[\w(].*[;{},]\s*$/.test(t)) return '';
    return t.replace(/\/\*.*?\*\//g, '').replace(/\s+/g, ' ').trim();
}

// Code lines of one side of a diff. Without keepCompileTime, static_assert statements and #include lines are dropped.
function codeLines(lines, keepCompileTime = false) {
    const out = [];
    let inAssert = false;
    for (const raw of lines) {
        const c = codePart(raw);
        if (!c) continue;
        if (!keepCompileTime) {
            if (inAssert || /^static_assert\s*\(/.test(c)) { inAssert = !/\)\s*;\s*$/.test(c); continue; }
            if (/^#\s*include\b/.test(c)) continue;
        }
        out.push(c);
    }
    return out.sort();
}

// 0 = nothing the compiler sees changed (comments, blank lines); 1 = compile-time only (static_assert, #include);
// 2 = an executable line changed.
function cxxDiffLevel(diffText) {
    const minus = [], plus = [];
    for (const l of diffText.split(/\r?\n/)) {
        if (l.startsWith('---') || l.startsWith('+++')) continue;
        if (l.startsWith('-')) minus.push(l.slice(1));
        else if (l.startsWith('+')) plus.push(l.slice(1));
    }
    const differ = (a, b) => a.length !== b.length || a.some((x, i) => x !== b[i]);
    if (differ(codeLines(minus), codeLines(plus))) return 2;
    return differ(codeLines(minus, true), codeLines(plus, true)) ? 1 : 0;
}

// True when a unified diff of a C/C++ file changes an executable line.
function cxxDiffIsExecutable(diffText) {
    return cxxDiffLevel(diffText) === 2;
}

function git(repo, args) {
    return execFileSync('git', ['-C', repo, ...args], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'], maxBuffer: 64 << 20 });
}

// True when a test reads one of the changed doc files (its file name appears in a file under a tests/ directory).
function docsReadByTests(repo, docs) {
    const names = [...new Set(docs.map((f) => f.split('/').pop()))];
    try {
        git(repo, ['grep', '-l', '-F', ...names.flatMap((n) => ['-e', n]), '--', ':(glob)**/tests/**', ':(glob)**/test/**']);
        return true;
    } catch {
        return false; // git grep exits 1 on no match
    }
}

// { level, exec, prod, readers, files, reason } for `files` changed over `range` (git diff arguments). level: 0 =
// nothing the compiler sees, 1 = compile-time only, 2 = executable. Exec / prod true when unsure (fail open). readers: a
// test reads a changed doc.
function classify(repo, range, files, untracked) {
    let level = 0;
    const docs = [];
    for (const f of files) {
        if (isDocFile(f)) { docs.push(f); continue; }
        if (CMAKE_FILE.test(f) && !untracked.includes(f)
            && cmakeDiffLevel(git(repo, ['diff', '-U0', '--no-ext-diff', '--no-textconv', ...range, '--', f])) === 0) continue;
        if (CXX_EXT.test(f) && !untracked.includes(f)) {
            const l = cxxDiffLevel(git(repo, ['diff', '-U0', '--no-ext-diff', '--no-textconv', ...range, '--', f]));
            if (l < 2) { level = Math.max(level, l); continue; }
        }
        level = 2;
        if (!TEST_PATH.test(f)) return { level, exec: true, prod: true, readers: true, files, reason: `${f} changes production` };
    }
    const readers = level < 2 && docs.length > 0 && docsReadByTests(repo, docs);
    const reason = level === 2 ? 'only test files changed' : level === 1 ? 'only static_asserts / #includes changed' : 'nothing the compiler sees changed';
    return { level, exec: level === 2, prod: false, readers, files, reason };
}

const filesIn = (repo, range) => git(repo, ['diff', '--name-only', ...range]).split('\n').filter(Boolean);

// How far back a clean tree looks for the newest commit the compiler sees.
const MAX_WALK = 50;

// The change set of `repo`, as classify() returns it, plus `codeCommit` / `codeTimeMs` when it was found by walking
// back past HEAD. With `base` (the command's --base <ref> or # change-base: <ref>), the working tree against <ref>.
// A dirty tree: the working tree against HEAD (untracked files included). A clean tree: from HEAD back over the
// commits that change nothing the compiler sees (docs, comments), up to and including the newest commit that does,
// so a docs commit on top of an unbuilt code commit still shows the code (it used to show only HEAD's own diff and
// blocked the build of that code, 2026-11-29). No such commit within MAX_WALK: HEAD's own diff.
function changeSet(repo, base) {
    const untracked = git(repo, ['ls-files', '--others', '--exclude-standard']).split('\n').filter(Boolean);
    if (base || filesIn(repo, ['HEAD']).length + untracked.length > 0) {
        const range = [base || 'HEAD'];
        const files = filesIn(repo, range).concat(untracked);
        // An explicit base with an empty diff: nothing changed.
        if (files.length === 0) return { level: 0, exec: false, prod: false, readers: false, files, reason: `nothing changed against ${base}` };
        return classify(repo, range, files, untracked);
    }
    const commits = git(repo, ['log', '--first-parent', '-n', String(MAX_WALK), '--format=%H %ct', 'HEAD'])
        .split('\n').filter(Boolean).map((l) => { const [hash, ct] = l.split(' '); return { hash, timeMs: Number(ct) * 1000 }; });
    for (let i = 0; i < commits.length; i++) {
        let own;
        try {
            const range = [`${commits[i].hash}^1`, commits[i].hash];
            own = classify(repo, range, filesIn(repo, range), []);
        } catch {
            break; // a root commit has no parent
        }
        if (own.level === 0) continue;
        if (i === 0) return own;  // HEAD itself is the newest commit the compiler sees
        const range = [`${commits[i].hash}^1`, 'HEAD'];
        return { ...classify(repo, range, filesIn(repo, range), []), codeCommit: commits[i].hash, codeTimeMs: commits[i].timeMs };
    }
    // No commit the compiler sees within MAX_WALK (or no history): HEAD's own diff, unknown = fail open.
    try {
        const range = ['HEAD^1', 'HEAD'];
        const files = filesIn(repo, range);
        if (files.length > 0) return classify(repo, range, files, []);
    } catch {
        // no parent
    }
    return { level: 2, exec: true, prod: true, readers: true, files: [], reason: 'no change set found' };
}

// The build dir and targets of a `cmake --build <dir> ... --target a b ...` line, or null.
function buildTargets(line) {
    if (typeof line !== 'string') return null;
    const dir = line.match(/--build\s+(?:"([^"]+)"|'([^']+)'|(\S+))/);
    const tgt = line.match(/--target((?:\s+(?!-)[^\s"';&|<>]+)+)/);  // up to the next option, pipe or redirection
    if (!dir || !tgt) return null;
    return { dir: dir[1] ?? dir[2] ?? dir[3], targets: tgt[1].trim().split(/\s+/) };
}

// The output files a build target writes into `dir` (a plugin bundle's binary, a test or tool executable).
function targetArtifacts(dir, target) {
    return [
        path.join(dir, 'VST3', 'Release', `${target}.vst3`, 'Contents', 'x86_64-win', `${target}.vst3`),
        path.join(dir, 'VST3', 'Release', `${target}.vst3`, 'Contents', 'x86_64-linux', `${target}.so`),
        path.join(dir, 'bin', 'Release', `${target}.exe`),
        path.join(dir, 'bin', 'Release', target),
    ];
}

// True when every target already has an output newer than `codeTimeMs` (the newest commit the compiler sees), i.e.
// the build would rebuild nothing. `mtimesByTarget`: for each target, the mtimes (ms) of its outputs that exist.
function artifactsCurrent(mtimesByTarget, codeTimeMs) {
    const targets = Object.keys(mtimesByTarget);
    return targets.length > 0 && targets.every((t) => mtimesByTarget[t].some((ms) => ms > codeTimeMs));
}

// True when the build on `line` would only rebuild outputs that are already newer than `codeTimeMs`.
function buildIsCurrent(line, repo, codeTimeMs) {
    const b = buildTargets(line);
    if (!b) return false; // no explicit targets: unknown, let it build
    const dir = path.isAbsolute(toWinPath(b.dir)) ? toWinPath(b.dir) : path.join(repo, b.dir);
    const mtimes = {};
    for (const t of b.targets) {
        mtimes[t] = targetArtifacts(dir, t).flatMap((p) => { try { return [fs.statSync(p).mtimeMs]; } catch { return []; } });
    }
    return artifactsCurrent(mtimes, codeTimeMs);
}

// Command position: start of a line or after ; & | (PowerShell "& 'exe'" included), optionally behind a path.
const AT_CMD = String.raw`(?:^|[;&|(]\s*)["']?(?:[^\s"';&|]*[\\/])?`;
const BIN_DIR = String.raw`[\\/]bin[\\/](?:Release|Debug|RelWithDebInfo)[\\/]`;

// What build / configure / generator / render / pluginval step a line runs, or null.
function buildStep(line) {
    if (typeof line !== 'string') return null;
    if (/(?:^|[;&|(]\s*)["']?(?:[^"';&|]*[\\/])?(?:cmake(?:\.exe)?|\$\{?cmake\}?)["']?\s+(?:--build|--preset|-S|-B|--fresh)\b/i.test(line))
        return 'a CMake build or configure';
    if (new RegExp(AT_CMD + String.raw`msbuild(?:\.exe)?["']?(?=\s|$)`, 'i').test(line)) return 'an MSBuild build';
    if (new RegExp(AT_CMD + String.raw`ninja(?:\.exe)?["']?(?=\s|$)`).test(line)) return 'a Ninja build';
    if (/pluginval(?:\.exe)?["']?\s.*--validate\b/i.test(line)) return 'pluginval';
    if (new RegExp(String.raw`(?:${BIN_DIR}|${AT_CMD})[\w-]*_generator(?:\.exe)?["']?(?=\s|$)`).test(line)) return 'a generator run (kit / preset regeneration)';
    if (/\bnode\s+\S*gen-screenshots\.js\b/.test(line)) return 'a screenshot render';
    if (new RegExp(String.raw`(?:${BIN_DIR}|${AT_CMD})krate-render(?:\.exe)?["']?(?=\s|$)`).test(line)) return 'an offline render';
    return null;
}

// What test run a line makes, or null.
function testRun(line) {
    if (typeof line !== 'string') return null;
    if (/\bnode\s+\S*run-(?:gate|cpu-tests)\.js\b/.test(line)) return 'a test gate';
    if (/\bnode\s+\S*run-close-lanes\.js\b(?!.*--dry-run)/.test(line)) return 'run-close-lanes.js';
    if (/(^|[\s"'`/\\])ctest(?:\.exe)?["']?\s+-/.test(line) && !/\s(-N|--show-only)\b/.test(line)) return 'ctest';
    if (new RegExp(String.raw`(?:${BIN_DIR}|${AT_CMD})[\w-]*_tests(?:\.exe)?["']?(?=\s|$)`).test(line)) return 'a test executable';
    if (/\bnode\s+--test\b/.test(line)) return 'node --test';
    return null;
}

const SPEC_SCRIPT = /^specs\/.+\.mjs$/;

// True when every test run of `cmd` is "node --test" on named specs/**/*.test.mjs files and nothing else, and an .mjs file
// under specs/ is among the changed `files`.
function specScriptTests(cmd, files) {
    const lines = cmd.split(/\r?\n/);
    if (!files.some((f) => SPEC_SCRIPT.test(f)) || lines.some((l) => heavyRun(l) || buildStep(l))) return false;
    const runs = lines.map(testRun).filter(Boolean);
    if (runs.length === 0 || runs.some((r) => r !== 'node --test')) return false;
    return [...cmd.matchAll(/\bnode\s+--test\b([^\r\n;&|<>#]*)/g)].every(([, args]) => {
        const operands = args.trim().split(/\s+/).filter((a) => a && !a.startsWith('--'));
        return operands.length > 0 && operands.every((a) => /^["']?(?:[^\s"']*\/)?specs\/[^\s"']+\.test\.mjs["']?$/.test(a) && !a.includes('..'));
    });
}

// A test-side file: anything under a tests/ or test/ directory (test TUs, their CMakeLists, test helpers).
const TEST_PATH = /(^|\/)tests?\//;

// A run that covers whole suites (not only the cases the change reaches), or null.
function wholeSuiteRun(line) {
    if (typeof line !== 'string') return null;
    if (/run-(?:gate|cpu-tests)\.js\b.*--scope[\s=]+all\b/.test(line)) return 'a --scope all run (whole suites)';
    if (/\bnode\s+\S*run-close-lanes\.js\b(?!.*--dry-run)/.test(line)) return 'run-close-lanes.js (whole suites)';
    if (/(^|[\s"'`/\\])ctest(?:\.exe)?["']?\s+-/.test(line) && !/\s(-R|--tests-regex|-L|--label-regex|-N|--show-only)\b/.test(line))
        return 'ctest without a test selection';
    return null;
}

function toWinPath(p) {
    const m = p.match(/^\/([a-zA-Z])\/(.*)$/);
    return m ? `${m[1].toUpperCase()}:/${m[2]}` : p;
}

// The repository a command acts on: a cd / Set-Location target, the path in front of tools/run-*.js or bin/<cfg>/,
// else the session cwd.
function repoOf(cmd, cwd) {
    const cands = [];
    const cd = cmd.match(/(?:^|[;&|(]\s*|\s)(?:cd|Set-Location|pushd|sl)\s+(?:-Path\s+|-LiteralPath\s+)?["']?([^"';&|\s)]+)/i);
    if (cd) cands.push(cd[1]);
    const tool = cmd.match(/["']?((?:[A-Za-z]:|\/[a-zA-Z])[^\s"']*?)[\\/]tools[\\/]run-(?:gate|close-lanes|cpu-tests)\.js/);
    if (tool) cands.push(tool[1]);
    const bin = cmd.match(/["']?((?:[A-Za-z]:|\/[a-zA-Z])[^\s"']*?)[\\/]bin[\\/](?:Release|Debug|RelWithDebInfo)[\\/]/);
    if (bin) cands.push(bin[1]);
    const dirArg = cmd.match(/(?:--build|--test-dir|--validate|-B)\s+["']?((?:[A-Za-z]:|\/[a-zA-Z])[^"';&|\s]*)/);
    if (dirArg) cands.push(dirArg[1]);
    if (cwd) cands.push(cwd);
    for (const c of cands) {
        // A build dir or exe that does not exist yet: judge the nearest existing ancestor.
        let p = toWinPath(c);
        while (!fs.existsSync(p) && path.dirname(p) !== p) p = path.dirname(p);
        try {
            return git(p, ['rev-parse', '--show-toplevel']).trim();
        } catch {
            // next candidate
        }
    }
    return null;
}

// The heavy run a command makes on a no-executable-line change set, with the evidence, or null.
function blocksNoExec(cmd, cwd) {
    if (typeof cmd !== 'string' || process.env.KRATE_ALLOW_HEAVY_TESTS === '1') return null;
    let heavy = null, build = null, test = null;
    const buildLines = [];
    for (const line of cmd.split(/\r?\n/)) {
        heavy = heavy || heavyRun(line);
        if (buildStep(line)) buildLines.push(line);
        build = build || buildStep(line);
        test = test || testRun(line);
    }
    if (!heavy && !build && !test) return null;
    const repo = repoOf(cmd, cwd);
    if (!repo) return null;
    const base = (cmd.match(/(?:--base[\s=]+|#\s*change-base:\s*)["']?([^\s"']+)/) || [])[1];
    let cs;
    try {
        cs = changeSet(repo, base);
    } catch {
        return null; // unknown --base ref: fail open
    }
    if (cs.level === 0) {
        if (build) return { heavy: build, repo, files: cs.files, nothing: true };
        if (specScriptTests(cmd, cs.files)) return null;
        if ((test || heavy) && !cs.readers) return { heavy: test || heavy, repo, files: cs.files, nothing: true };
    }
    // HEAD only adds docs or comments on top of the newest code commit: a build is needed only if that code was never
    // built. Every requested target already newer than that commit = a rebuild of nothing.
    if (cs.codeCommit && build && buildLines.every((l) => buildIsCurrent(l, repo, cs.codeTimeMs))) {
        return { heavy: build, repo, files: cs.files, nothing: true, builtAfter: cs.codeCommit };
    }
    if (!cs.exec && heavy) return { heavy, repo, files: cs.files, testOnly: false };
    if (!cs.exec) return null;
    if (cs.prod) return null;
    let whole = null;
    for (const line of cmd.split(/\r?\n/)) { whole = wholeSuiteRun(line); if (whole) break; }
    return whole ? { heavy: whole, repo, files: cs.files, testOnly: true } : null;
}

const MESSAGE_TESTONLY = (b) => `BLOCKED by tools/hooks/guard-test-scope.js: ${b.heavy}, but the change set in ${b.repo}
changes no production line (only test files, docs, specs or workflow text):
  ${b.files.slice(0, 12).join('\n  ')}${b.files.length > 12 ? `\n  ... ${b.files.length - 12} more` : ''}
An untouched case cannot change its verdict. Run the changed cases: node tools/run-gate.js --share 2 --filter '...' <exe>
(--scope affected, the default, covers every changed test TU, including its [long] cases if the filter keeps them).
"# gate-all-ok" does not pass this rule. Only the user can, by starting Claude Code with KRATE_ALLOW_HEAVY_TESTS=1.`;

const MESSAGE_NOTHING = (b) => b.builtAfter ? `BLOCKED by tools/hooks/guard-test-scope.js: ${b.heavy}, but every requested target
was already built after ${b.builtAfter.slice(0, 8)}, the newest commit the compiler sees; the commits since change only
docs or comments. The build would rebuild nothing. If the build dir was built from another commit, put
"# change-base: <that commit>" on the line.` : `BLOCKED by tools/hooks/guard-test-scope.js: ${b.heavy}, but the change set in ${b.repo}
changes nothing a compiler sees (only comments, blank lines, docs, specs or workflow text):
  ${b.files.slice(0, 12).join('\n  ')}${b.files.length > 12 ? `\n  ... ${b.files.length - 12} more` : ''}
A comment cannot change what a compiler, a generator or a test produces: no build, no regeneration, no render,
no pluginval, no test. Commit it. (A test that reads a changed doc file may run; its exe needs no build.)
A build dir last built from an older commit: put "# change-base: <that commit>" on the line.
"# gate-all-ok" does not pass this rule. Only the user can, by starting Claude Code with KRATE_ALLOW_HEAVY_TESTS=1.`;

const MESSAGE_NOEXEC = (b) => b.nothing ? MESSAGE_NOTHING(b) : b.testOnly ? MESSAGE_TESTONLY(b) : `BLOCKED by tools/hooks/guard-test-scope.js: ${b.heavy}, but the change set in ${b.repo}
has no executable line (only comments, static_asserts, #includes, docs, specs or workflow text):
  ${b.files.slice(0, 12).join('\n  ')}${b.files.length > 12 ? `\n  ... ${b.files.length - 12} more` : ''}
No test verdict can move. A static_assert / #include change gets a build and at most the scoped gate with ~[long]
(node tools/run-gate.js --share 2 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' <exe>).
"# gate-all-ok" does not pass this rule. Only the user can, by starting Claude Code with KRATE_ALLOW_HEAVY_TESTS=1.`;

function selfTestNoExec() {
    let failed = 0;
    const heavy = [
        "node tools/run-gate.js --share 4 --scope all --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[.]' membrum_tests   # gate-all-ok: x",
        "node tools/run-gate.js --share 2 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[.]' membrum_tests",
        'node tools/run-gate.js --share 2 membrum_tests',
        "node tools/run-gate.js --share 2 --filter '[long]' membrum_tests",
        'node tools/run-cpu-tests.js membrum_tests',
        'node tools/run-close-lanes.js --out f:/tmp/x',
        'build/windows-x64-release/bin/Release/membrum_tests.exe "[long]"',
    ];
    const light = [
        "node tools/run-gate.js --share 2 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' membrum_tests",
        'build/windows-x64-release/bin/Release/membrum_tests.exe "Factory kits: no two enabled pads of a kit share one voice"',
        'node tools/run-close-lanes.js --dry-run',
        'git status',
    ];
    for (const c of heavy) if (!heavyRun(c)) { failed++; console.log(`FAIL (heavy not seen): ${c}`); }
    for (const c of light) if (heavyRun(c)) { failed++; console.log(`FAIL (light seen as heavy): ${c}`); }
    const d = (minus, plus) => ['--- a/x.h', '+++ b/x.h', ...minus.map((l) => '-' + l), ...plus.map((l) => '+' + l)].join('\n');
    const nonExec = [
        d(['    // old comment'], ['    // new comment', '    // second line']),
        d(['    kUiModeId = 280,  // {Acoustic, Extended}'], ['    kUiModeId = 280,  // {Simple, Advanced}']),
        d([' * old doc'], [' * new doc', ' */']),
        d([], ['static_assert(kA + kB', '              == 5037,', '              "last ID stated above");', '#include <tuple>']),
        d(['    x = 1;  // a'], ['    x = 1;']),
    ];
    const exec = [
        d(['    x = 1;'], ['    x = 2;']),
        d(['    const char* u = "https://a.b";'], ['    const char* u = "https://c.d";']),
        d([], ['    doThing();  // new call']),
        d(['static_assert(a == 1, "m");', '    y = 3;'], ['static_assert(a == 1, "m2");']),
    ];
    for (const t of nonExec) if (cxxDiffIsExecutable(t)) { failed++; console.log(`FAIL (comment-only seen as executable):\n${t}`); }
    for (const t of exec) if (!cxxDiffIsExecutable(t)) { failed++; console.log(`FAIL (executable seen as comment-only):\n${t}`); }
    if (toWinPath('/f/projects/iterum-laneb') !== 'F:/projects/iterum-laneb') { failed++; console.log('FAIL toWinPath'); }
    const whole = [heavy[0], heavy[5], 'ctest --test-dir build -C Release -j 30', 'node tools/run-cpu-tests.js --scope all membrum_tests'];
    const notWhole = [heavy[1], heavy[2], heavy[4], light[0], light[2]];
    for (const c of whole) if (!wholeSuiteRun(c)) { failed++; console.log(`FAIL (whole-suite not seen): ${c}`); }
    for (const c of notWhole) if (wholeSuiteRun(c)) { failed++; console.log(`FAIL (scoped seen as whole-suite): ${c}`); }
    const testPaths = ['plugins/membrum/tests/unit/docs/test_docs_match_engine.cpp', 'plugins/membrum/tests/CMakeLists.txt', 'dsp/tests/unit/core/x.cpp', 'tools/site/tests/gen-site.test.js'];
    const prodPaths = ['plugins/membrum/src/dsp/drum_voice.h', 'tools/membrum_preset_generator.cpp', 'plugins/membrum/CMakeLists.txt', 'dsp/include/krate/dsp/core/db_utils.h'];
    for (const p of testPaths) if (!TEST_PATH.test(p)) { failed++; console.log(`FAIL (test path not seen): ${p}`); }
    for (const p of prodPaths) if (TEST_PATH.test(p)) { failed++; console.log(`FAIL (production path seen as test): ${p}`); }
    // Fourth rule: levels, build steps, test runs.
    const levels = [
        [d(['    // old'], ['    // new']), 0],
        [d([' * old doc'], [' * new doc', ' */']), 0],
        [d([], ['', '    /* block */']), 0],
        [d([], ['#include <tuple>']), 1],
        [d([], ['static_assert(kA == 5, "m");']), 1],
        [d(['    x = 1;'], ['    x = 2;']), 2],
        [d([], ['    *p = 3;']), 2],
        [d(['    *out++ = a;'], ['    *out++ = b;']), 2],
    ];
    for (const [t, want] of levels) if (cxxDiffLevel(t) !== want) { failed++; console.log(`FAIL (level ${cxxDiffLevel(t)}, want ${want}):\n${t}`); }
    // A CMake source-list edit is something a build reads, never a doc (CMakeLists.txt ends in .txt).
    const docFiles = [['specs/x/spec.md', true], ['notes.txt', true], ['CMakeLists.txt', false],
        ['plugins/seraphis/tests/CMakeLists.txt', false], ['cmake/KratePlugin.cmake', false], ['CMakePresets.json', false]];
    for (const [f, want] of docFiles) if (isDocFile(f) !== want) { failed++; console.log(`FAIL (doc ${!want}, want ${want}): ${f}`); }
    const cm = (minus, plus) => ['--- a/CMakeLists.txt', '+++ b/CMakeLists.txt', ...minus.map((l) => '-' + l), ...plus.map((l) => '+' + l)].join('\n');
    const cmakeLevels = [
        [cm([], ['    plugins/iterum/src/processor/processor.cpp']), 2],
        [cm(['    tools/a.cpp'], ['    tools/b.cpp']), 2],
        [cm([], ['# The generator saves what getState writes.', '']), 0],
        [cm(['target_link_libraries(x PRIVATE a)  # old'], ['target_link_libraries(x PRIVATE a)  # new']), 0],
        [cm(['check_cxx_compiler_flag("-W#a" X)'], ['check_cxx_compiler_flag("-W#b" X)']), 2],
    ];
    for (const [t, want] of cmakeLevels) if (cmakeDiffLevel(t) !== want) { failed++; console.log(`FAIL (cmake level ${cmakeDiffLevel(t)}, want ${want}):\n${t}`); }
    const builds = [
        '"/c/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target membrum_tests',
        "$env:PROGRAMDATA='F:/tmp/x'; & 'C:/Program Files/CMake/bin/cmake.exe' --build F:/projects/iterum-laneb/build/windows-x64-release --config Release --target Membrum -- '-m:2' '/nr:false'",
        '"/c/Program Files/CMake/bin/cmake.exe" --preset windows-x64-release',
        'msbuild build/x.sln /m:2',
        'ninja -C build/windows-ninja membrum_tests',
        'tools/pluginval.exe --strictness-level 5 --validate "build/windows-x64-release/VST3/Release/Membrum.vst3"',
        'build/windows-x64-release/bin/Release/membrum_preset_generator.exe --out f:/tmp/kits',
        "& 'F:/projects/iterum-laneb/build/windows-x64-release/bin/Release/membrum_preset_generator.exe'",
        'node tools/gen-screenshots.js membrum',
        '"$CMAKE" --build build/windows-x64-release --config Release',
        'cd /f/projects/iterum-laneb && cmake --build build --target membrum_tests',
    ];
    const notBuilds = [
        './tools/run-clang-tidy.ps1 -Target membrum -BuildDir build/windows-ninja -Jobs 4',
        'git grep -n membrum_preset_generator -- tools',
        'grep -n "cmake --build" CLAUDE.md',
        'cmake -E echo hi',
        'git status',
    ];
    const tests = [
        "node tools/run-gate.js --share 2 --filter '~[long]~[.]' membrum_tests",
        'build/windows-x64-release/bin/Release/membrum_tests.exe "Some case"',
        "& 'F:/projects/iterum-laneb/build/windows-x64-release/bin/Release/membrum_tests.exe' '[docs]'",
        'ctest --test-dir build -C Release -j 30 -R "x"',
        'node tools/run-cpu-tests.js membrum_tests',
        'node --test tools/site/tests/',
    ];
    const notTests = [
        'git grep -n membrum_tests -- plugins',
        'ctest --test-dir build -C Release -N',
        'node tools/run-close-lanes.js --dry-run',
        'node tools/lint-serial-test-runs.js',
        'node tools/hooks/guard-test-scope.js --self-test',
    ];
    for (const c of builds) if (!buildStep(c)) { failed++; console.log(`FAIL (build not seen): ${c}`); }
    for (const c of notBuilds) if (buildStep(c)) { failed++; console.log(`FAIL (seen as build): ${c}`); }
    for (const c of tests) if (!testRun(c)) { failed++; console.log(`FAIL (test run not seen): ${c}`); }
    for (const c of notTests) if (testRun(c)) { failed++; console.log(`FAIL (seen as test run): ${c}`); }
    // node --test on the scripts under specs/: allowed alone, and only when such a script changed.
    const script = ['specs/krate-demo-phase17/evidence/test-profile.mjs', 'specs/krate-demo-phase17/spec.md'];
    const T1 = 'node --test specs/krate-demo-phase17/evidence/test-profile.test.mjs';
    const specCases = [
        [T1, script, true],
        [`cd /f/projects/iterum && ${T1} specs/x/evidence/b.test.mjs > f:/tmp/t.log 2>&1; tail -3 f:/tmp/t.log`, script, true],
        ['node --test --test-reporter=tap "F:/projects/iterum/specs/x/evidence/*.test.mjs"', script, true],
        [T1, ['specs/krate-demo-phase17/spec.md'], false],                  // only documents changed
        [T1, ['.claude/workflows/x.mjs'], false],                           // no script under specs/
        ['node --test', script, false],                                     // no file named: everything
        ['node --test tools/site/tests/', script, false],
        ['node --test specs/../apps/krate-demo/contracts/a.test.mjs', script, false],
        [`${T1} apps/krate-demo/contracts/demo-file/a.test.mjs`, script, false],
        [`${T1} && node --test tools/hooks/tests/`, script, false],
        [`${T1} && node tools/run-gate.js --filter '~[long]' shared_tests`, script, false],
        [`${T1}\nbuild/x/bin/Release/shared_tests.exe "A case"`, script, false],
        [`cmake --build build --target shared_tests && ${T1}`, script, false],
        [`${T1}\nnode tools/run-cpu-tests.js shared_tests`, script, false],
        ['git status', script, false],
    ];
    for (const [c, files, want] of specCases) if (specScriptTests(c, files) !== want) { failed++; console.log(`FAIL (spec script tests, want ${want}): ${c}`); }
    // A clean tree whose HEAD adds only docs on top of a code commit: which targets a build names, and whether their
    // outputs are already newer than that commit (2026-11-29: a docs commit blocked the build of an unbuilt fix).
    const targetCases = [
        ['"/c/Program Files/CMake/bin/cmake.exe" --build build/windows-x64-release --config Release --target Gradus Ruinae -- -m:2',
            'build/windows-x64-release', ['Gradus', 'Ruinae']],
        ["& 'C:/Program Files/CMake/bin/cmake.exe' --build F:/projects/iterum-laneb/build/windows-x64-release --config Release --target Membrum -- '-m:2'",
            'F:/projects/iterum-laneb/build/windows-x64-release', ['Membrum']],
        ['cmake --build build --target membrum_tests shared_tests > f:/tmp/b.log 2>&1', 'build', ['membrum_tests', 'shared_tests']],
        ['"$CMAKE" --build build/windows-x64-release --config Release', null, null],
    ];
    for (const [line, dir, targets] of targetCases) {
        const got = buildTargets(line);
        const ok = dir === null ? got === null : got && got.dir === dir && got.targets.join(',') === targets.join(',');
        if (!ok) { failed++; console.log(`FAIL (build targets ${JSON.stringify(got)}): ${line}`); }
    }
    const currentCases = [
        [{ Gradus: [2000], Ruinae: [3000] }, 1000, true],   // both built after the code commit
        [{ Gradus: [2000], Ruinae: [500] }, 1000, false],   // Ruinae built before it: stale
        [{ Gradus: [2000], Ruinae: [] }, 1000, false],      // Ruinae never built
        [{}, 1000, false],                                  // no targets: unknown, build
        [{ x: [500, 1500] }, 1000, true],                   // any output newer counts
    ];
    for (const [mt, t, want] of currentCases) if (artifactsCurrent(mt, t) !== want) { failed++; console.log(`FAIL (current ${JSON.stringify(mt)} vs ${t}, want ${want})`); }
    const n = heavy.length + light.length + nonExec.length + exec.length + 1 + whole.length + notWhole.length + testPaths.length + prodPaths.length
        + levels.length + docFiles.length + cmakeLevels.length + builds.length + notBuilds.length + tests.length + notTests.length + targetCases.length + currentCases.length + specCases.length;
    console.log(failed ? `guard-test-scope no-exec self-test: ${failed} FAILED` : `guard-test-scope no-exec self-test: ${n} cases OK`);
    return failed;
}

function selfTest() {
    const block = [
        "node tools/run-gate.js --scope all --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' ruinae_tests",
        "node tools/run-gate.js --share 4 --filter 'x' --scope=all ruinae_tests > f:/tmp/g.log 2>&1",
        'node tools/run-cpu-tests.js --scope all ruinae_tests',
        'node tools/run-close-lanes.js --out f:/tmp/close',
        'ctest --test-dir build/windows-x64-release -C Release -j 30 --output-on-failure',
        '"/c/Program Files/CMake/bin/ctest.exe" --test-dir "F:/projects/iterum/build" -C Release -j 30 -V',
    ];
    const allow = [
        "node tools/run-gate.js --share 4 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' ruinae_tests",
        "node tools/run-gate.js --base main --filter '~[performance]~[perf]~[benchmark]~[!benchmark]' ruinae_tests",
        'node tools/run-cpu-tests.js ruinae_tests',
        "node tools/run-gate.js --scope all --filter 'x' ruinae_tests   # gate-all-ok: audit measurement lane",
        'node tools/run-close-lanes.js --dry-run',
        'ctest --test-dir build -C Release -j 30 -R "sineFold" --output-on-failure',
        'ctest --test-dir build -C Release -N',
        'Do NOT use `ctest -R dsp_core_tests` here',
        'ctest is serial by default',
        'tools/run-close-lanes.js keeps it out of the pool',
    ];
    let failed = selfTestNoExec();
    for (const c of block) if (!blocks(c)) { failed++; console.log(`FAIL (should block): ${c}`); }
    for (const c of allow) if (blocks(c)) { failed++; console.log(`FAIL (should allow): ${c}`); }
    console.log(failed ? `guard-test-scope self-test: ${failed} FAILED` : `guard-test-scope self-test: ${block.length + allow.length} cases OK`);
    process.exit(failed ? 1 : 0);
}

if (require.main === module) {
    if (process.argv.includes('--self-test')) selfTest();
    let data = '';
    process.stdin.setEncoding('utf8');
    process.stdin.on('data', (c) => (data += c));
    process.stdin.on('end', () => {
        try {
            const env = JSON.parse(data || '{}');
            const cmd = env.tool_input && env.tool_input.command;
            const what = blocks(cmd);
            if (what) {
                process.stderr.write(MESSAGE(what) + '\n');
                process.exit(2);
            }
            const noExec = blocksNoExec(cmd, env.cwd);
            if (noExec) {
                process.stderr.write(MESSAGE_NOEXEC(noExec) + '\n');
                process.exit(2);
            }
        } catch {
            // fail open
        }
        process.exit(0);
    });
    if (process.stdin.isTTY) process.exit(0);
}

module.exports = { blocks, violation, heavyRun, wholeSuiteRun, cxxDiffIsExecutable, cxxDiffLevel, buildStep, testRun, changeSet, blocksNoExec, buildTargets, artifactsCurrent };
