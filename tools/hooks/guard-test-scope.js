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
// included), or HEAD's own first-parent diff when the tree is clean; a command with --base <ref> is judged on the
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
//
// Reads the PreToolUse JSON envelope on stdin; exit 2 blocks. Fail-open on any parse problem.
//   node tools/hooks/guard-test-scope.js --self-test
// ==============================================================================
'use strict';

const { execFileSync } = require('child_process');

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
    if (t === '' || t.startsWith('/*') || t.startsWith('*') || t.startsWith('*/')) return '';
    return t.replace(/\/\*.*?\*\//g, '').replace(/\s+/g, ' ').trim();
}

// Code lines of one side of a diff, minus static_assert statements and #include lines (compile-time only).
function codeLines(lines) {
    const out = [];
    let inAssert = false;
    for (const raw of lines) {
        const c = codePart(raw);
        if (!c) continue;
        if (inAssert || /^static_assert\s*\(/.test(c)) { inAssert = !/\)\s*;\s*$/.test(c); continue; }
        if (/^#\s*include\b/.test(c)) continue;
        out.push(c);
    }
    return out.sort();
}

// True when a unified diff of a C/C++ file changes an executable line.
function cxxDiffIsExecutable(diffText) {
    const minus = [], plus = [];
    for (const l of diffText.split(/\r?\n/)) {
        if (l.startsWith('---') || l.startsWith('+++')) continue;
        if (l.startsWith('-')) minus.push(l.slice(1));
        else if (l.startsWith('+')) plus.push(l.slice(1));
    }
    const a = codeLines(minus), b = codeLines(plus);
    return a.length !== b.length || a.some((x, i) => x !== b[i]);
}

function git(repo, args) {
    return execFileSync('git', ['-C', repo, ...args], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'], maxBuffer: 64 << 20 });
}

// { exec: bool, files: [...], reason } for the change set of `repo`. exec true when unsure (fail open).
// With `base` (the command's --base <ref>), the change set is the working tree against that ref.
function changeSet(repo, base) {
    let range = [base || 'HEAD'];
    let files = git(repo, ['diff', '--name-only', ...range]).split('\n').filter(Boolean);
    const untracked = git(repo, ['ls-files', '--others', '--exclude-standard']).split('\n').filter(Boolean);
    files = files.concat(untracked);
    if (files.length === 0 && !base) {
        range = ['HEAD^1', 'HEAD'];
        files = git(repo, ['diff', '--name-only', ...range]).split('\n').filter(Boolean);
    }
    if (files.length === 0) return { exec: true, prod: true, files, reason: 'no change set found' };
    let exec = false;
    for (const f of files) {
        if (DOC_DIR.test(f) || DOC_FILE.test(f) || DOC_EXT.test(f)) continue;
        if (CXX_EXT.test(f) && !untracked.includes(f)
            && !cxxDiffIsExecutable(git(repo, ['diff', '-U0', '--no-ext-diff', '--no-textconv', ...range, '--', f]))) continue;
        exec = true;
        if (!TEST_PATH.test(f)) return { exec: true, prod: true, files, reason: `${f} changes production` };
    }
    return { exec, prod: false, files, reason: exec ? 'only test files changed' : 'no executable line changed' };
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
    if (cwd) cands.push(cwd);
    for (const c of cands) {
        try {
            return git(toWinPath(c), ['rev-parse', '--show-toplevel']).trim();
        } catch {
            // next candidate
        }
    }
    return null;
}

// The heavy run a command makes on a no-executable-line change set, with the evidence, or null.
function blocksNoExec(cmd, cwd) {
    if (typeof cmd !== 'string' || process.env.KRATE_ALLOW_HEAVY_TESTS === '1') return null;
    let heavy = null;
    for (const line of cmd.split(/\r?\n/)) { heavy = heavyRun(line); if (heavy) break; }
    if (!heavy) return null;
    const repo = repoOf(cmd, cwd);
    if (!repo) return null;
    const base = (cmd.match(/--base[\s=]+["']?([^\s"']+)/) || [])[1];
    let cs;
    try {
        cs = changeSet(repo, base);
    } catch {
        return null; // unknown --base ref: fail open
    }
    if (!cs.exec) return { heavy, repo, files: cs.files, testOnly: false };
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

const MESSAGE_NOEXEC = (b) => b.testOnly ? MESSAGE_TESTONLY(b) : `BLOCKED by tools/hooks/guard-test-scope.js: ${b.heavy}, but the change set in ${b.repo}
has no executable line (only comments, static_asserts, #includes, docs, specs or workflow text):
  ${b.files.slice(0, 12).join('\n  ')}${b.files.length > 12 ? `\n  ... ${b.files.length - 12} more` : ''}
No test verdict can move. A C++ comment change gets a build and at most the scoped gate with ~[long]
(node tools/run-gate.js --share 2 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' <exe>);
a docs-only change runs only the tests and lints that read the changed files. "# gate-all-ok" does not pass
this rule. Only the user can, by starting Claude Code with KRATE_ALLOW_HEAVY_TESTS=1.`;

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
    const n = heavy.length + light.length + nonExec.length + exec.length + 1 + whole.length + notWhole.length + testPaths.length + prodPaths.length;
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

module.exports = { blocks, violation, heavyRun, wholeSuiteRun, cxxDiffIsExecutable, changeSet, blocksNoExec };
