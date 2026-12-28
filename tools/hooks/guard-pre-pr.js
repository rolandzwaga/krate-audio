#!/usr/bin/env node
// ==============================================================================
// guard-pre-pr.js  —  PreToolUse hook (Bash, PowerShell)
// ==============================================================================
// Blocks `git push` and `gh pr create` unless tools/pre-pr-check.js has passed on the exact commit being pushed.
//
// WHY: a PR was opened from a branch whose Windows build had compiler warnings nobody checked; CI's Windows leg
// ran ~1 h and then failed on tools/check-build-warnings.js (2026-11-29). A local incremental build does not
// print the warnings of files it compiled in an earlier run, so "it built" proves nothing. pre-pr-check.js
// builds incrementally (Windows, then Linux in WSL) and checks each tree's warning ledger, which keeps the warnings
// of earlier builds; it also runs the commit-gate lints and the bundle validator, and writes
// <git-dir>/krate-pre-pr.json. This hook reads that record: green and for HEAD, or the push is blocked.
//
// Not gated: dry runs (-n / --dry-run), deletions (--delete / -d / ":branch"). Override (the user only, never the
// agent): KRATE_ALLOW_UNCHECKED_PUSH=1 in Claude Code's environment. Fails open on any parse/IO/git problem.
// Also not gated (user, 2026-12-27): the exact command `git push origin feat/krate-demo` (UNCHECKED_BRANCH_PUSH).
//
//   node tools/hooks/guard-pre-pr.js --self-test
// ==============================================================================
'use strict';

const { execFileSync } = require('child_process');
const fs = require('fs');
const path = require('path');
const { commandDir } = require('./commit-target');

const RECORD = 'krate-pre-pr.json';

/// Matchers for commandDir: a push that sends commits, and `gh pr create` (alias `new`).
const GATED = {
    git: (sub, rest) =>
        sub === 'push' && !rest.some((w) => ['-n', '--dry-run', '-d', '--delete'].includes(w) || /^\+?:/.test(w)),
    gh: (words) => words[0] === 'pr' && ['create', 'new'].includes(words[1]),
};

/// The one push that needs no check: a plain push of feat/krate-demo, which starts no CI until its single PR is opened.
/// The whole command must match, with at most a `cd <dir> &&` before it: no flag, refspec, other branch or second command.
const UNCHECKED_BRANCH_PUSH = /^\s*(?:cd [\w/:.\\-]+ && )?git push origin feat\/krate-demo\s*$/;

/// Paths that can change what the compiler sees. A commit that touches none of them (docs, presets, data, tools,
/// workflows, editor config) cannot add a compiler warning, so it does not need the check again.
const BUILD_INPUT =
    /\.(c|cc|cpp|cxx|h|hh|hpp|hxx|inl|ipp|m|mm|cmake|in)$|(^|\/)CMakeLists\.txt$|^CMakePresets\.json$|^extern\//i;
const buildInputs = (paths) => paths.filter((p) => BUILD_INPUT.test(p));

/// Why the record does not cover head, or null when it does. coversBranch: the record's base is at or before the
/// merge-base of HEAD and origin/main (a check with --base HEAD~1 must not unlock a push of the whole branch).
/// laterInputs: when the record is for an earlier commit, the build inputs changed between it and HEAD ([] = none);
/// null when the record's commit is not an ancestor of HEAD.
function recordProblem(record, head, coversBranch = true, laterInputs = null) {
    if (!record) return 'no pre-PR check has run in this worktree';
    if (record.head !== head) {
        const at = String(record.head).slice(0, 8);
        if (!laterInputs) return `the last check ran on ${at}, which is not an ancestor of HEAD ${head.slice(0, 8)}`;
        if (laterInputs.length) {
            const shown = laterInputs.slice(0, 5).join(', ') + (laterInputs.length > 5 ? `, +${laterInputs.length - 5} more` : '');
            return `the commits after the last check (${at}) change build inputs: ${shown}`;
        }
    }
    if (!coversBranch) return `the check measured from ${String(record.base).slice(0, 8)}, after the branch's merge-base with origin/main`;
    if (record.verdict !== 'green') {
        return `the check on HEAD is ${record.verdict || 'unfinished'}${record.failed ? `: ${record.failed.join(', ')}` : ''}`;
    }
    return null;
}

function readStdin() {
    return new Promise((resolve) => {
        let data = '';
        process.stdin.setEncoding('utf8');
        process.stdin.on('data', (c) => (data += c));
        process.stdin.on('end', () => resolve(data));
        if (process.stdin.isTTY) resolve('');
    });
}

const git = (dir, args) =>
    execFileSync('git', args, { cwd: dir, stdio: ['ignore', 'pipe', 'ignore'] }).toString().trim();

function selfTest() {
    const win = { platform: 'win32', home: 'C:/Users/u' };
    const start = 'F:/projects/iterum';
    const cases = [
        ['git push', start],
        ['git push -u origin feature/ui-zoom', start],
        ['cd /f/projects/iterum-laneb && git push origin HEAD', 'F:/projects/iterum-laneb'],
        ['git -C F:/w push', 'F:/w'],
        ['gh pr create --title x --body-file b.md', start],
        ['gh pr new', start],
        ['git status; gh pr create', start],
        ['git push --force-with-lease', start],
        ['git push --delete origin old', null],
        ['git push -d origin old', null],
        ['git push origin :old', null],
        ['git push -n', null],
        ['git push --dry-run origin x', null],
        ['git status', null],
        ['git log --grep push', null],
        ['gh pr view 12', null],
        ['gh pr list', null],
        ['echo "git push"', null],
        ['git commit -m "then git push"', null],
        ['git add tools/hooks/guard-pre-pr.js', null],
    ];
    let failed = 0;
    const norm = (d) => (d === null ? null : d.replace(/\\/g, '/'));
    for (const [cmd, want] of cases) {
        const got = norm(commandDir(cmd, start, win, GATED));
        if (got !== want) {
            ++failed;
            console.log(`self-test FAIL: ${cmd}\n  want ${want}, got ${got}`);
        }
    }
    const pushes = [
        ['git push origin feat/krate-demo', true],
        ['cd /f/projects/iterum && git push origin feat/krate-demo', true],
        ['git push', false],
        ['git push origin main', false],
        ['git push origin feat/krate-demo-2', false],
        ['git push origin feat/krate-demo:main', false],
        ['git push origin feat/krate-demo main', false],
        ['git push origin +feat/krate-demo', false],
        ['git push --force origin feat/krate-demo', false],
        ['git push origin feat/krate-demo --force', false],
        ['git push origin feat/krate-demo && gh pr create', false],
        ['git push origin feat/krate-demo\ngh pr create', false],
        ['gh pr create --head feat/krate-demo', false],
    ];
    for (const [cmd, want] of pushes) {
        if (UNCHECKED_BRANCH_PUSH.test(cmd) !== want) {
            ++failed;
            console.log(`self-test FAIL: unchecked push ${JSON.stringify(cmd)}, want ${want}`);
        }
    }
    const head = 'a'.repeat(40);
    const records = [
        [null, head, true],
        [{ head, verdict: 'green' }, head, false],
        [{ head: 'b'.repeat(40), verdict: 'green' }, head, true],
        [{ head, verdict: 'red', failed: ['windows warnings'] }, head, true],
        [{ head }, head, true],
        [{ head, verdict: 'green' }, head, true, false],
    ];
    const older = 'c'.repeat(40);
    records.push(
        [{ head: older, verdict: 'green' }, head, false, true, []], // later commits touch no build input
        [{ head: older, verdict: 'green' }, head, true, true, ['plugins/x/src/a.cpp']], // they do
        [{ head: older, verdict: 'green' }, head, true, true, null], // record not an ancestor (rebased away)
        [{ head: older, verdict: 'red' }, head, true, true, []], // red stays red
    );
    for (const [rec, h, wantProblem, covers = true, later = null] of records) {
        const problem = recordProblem(rec, h, covers, later);
        if ((problem !== null) !== wantProblem) {
            ++failed;
            console.log(`self-test FAIL: record ${JSON.stringify(rec)}\n  want ${wantProblem ? 'a problem' : 'none'}, got ${problem}`);
        }
    }
    const inputs = buildInputs(['.serena/compile_commands.json', 'README.md', 'plugins/a/docs/x.md',
        'plugins/a/resources/presets/p.vstpreset', 'tools/pre-pr-check.js', 'plugins/a/version.json',
        'dsp/include/krate/dsp/core/a.h', 'plugins/a/src/b.cpp', 'plugins/a/CMakeLists.txt', 'cmake/x.cmake',
        'CMakePresets.json', 'extern/vst3sdk/x.txt', '.github/workflows/ci.yml', 'plugins/a/src/version.h.in', 'x.mm']);
    const wantInputs = ['dsp/include/krate/dsp/core/a.h', 'plugins/a/src/b.cpp', 'plugins/a/CMakeLists.txt', 'cmake/x.cmake',
        'CMakePresets.json', 'extern/vst3sdk/x.txt', 'plugins/a/src/version.h.in', 'x.mm'];
    if (JSON.stringify(inputs) !== JSON.stringify(wantInputs)) {
        ++failed;
        console.log(`self-test FAIL: buildInputs\n  want ${JSON.stringify(wantInputs)}\n  got  ${JSON.stringify(inputs)}`);
    }
    const total = cases.length + pushes.length + records.length + 1;
    console.log(failed ? `guard-pre-pr self-test: ${failed} of ${total} FAILED` : `guard-pre-pr self-test: ${total} cases OK`);
    process.exit(failed ? 1 : 0);
}

if (process.argv[2] === '--self-test') selfTest();

(async () => {
    let payload;
    try {
        payload = JSON.parse(await readStdin());
    } catch {
        process.exit(0);
    }
    const cmd = (payload && payload.tool_input && payload.tool_input.command) || '';
    if (!cmd || process.env.KRATE_ALLOW_UNCHECKED_PUSH === '1') process.exit(0);
    if (UNCHECKED_BRANCH_PUSH.test(cmd)) process.exit(0);

    const fallback = path.resolve(__dirname, '..', '..');
    const start = payload.cwd && fs.existsSync(payload.cwd) ? payload.cwd : fallback;
    const dir = commandDir(cmd, start, {}, GATED);
    if (dir === null) process.exit(0);

    let head, recordPath;
    try {
        head = git(dir, ['rev-parse', 'HEAD']);
        recordPath = path.resolve(dir, git(dir, ['rev-parse', '--git-path', RECORD]));
    } catch {
        process.exit(0);
    }
    let record = null;
    try {
        record = JSON.parse(fs.readFileSync(recordPath, 'utf8'));
    } catch { /* no record: blocked below */ }

    let covers = true;
    if (record && record.base) {
        try {
            const mergeBase = git(dir, ['merge-base', 'HEAD', 'origin/main']);
            execFileSync('git', ['merge-base', '--is-ancestor', record.base, mergeBase], { cwd: dir, stdio: 'ignore' });
        } catch (err) {
            covers = typeof err.status === 'number' && err.status === 1 ? false : covers; // 1 = not an ancestor
        }
    }
    // A green check on an earlier commit still covers HEAD when nothing after it changes a build input.
    let laterInputs = null;
    if (record && record.head && record.head !== head) {
        try {
            execFileSync('git', ['merge-base', '--is-ancestor', record.head, head], { cwd: dir, stdio: 'ignore' });
            laterInputs = buildInputs(git(dir, ['diff', '--name-only', record.head, head]).split(/\r?\n/).filter(Boolean));
        } catch { /* not an ancestor (or unknown commit): laterInputs stays null */ }
    }
    const problem = recordProblem(record, head, covers, laterInputs);
    if (problem === null) process.exit(0);
    process.stderr.write(
        `BLOCKED: no green pre-PR check for HEAD ${head.slice(0, 8)} (${problem}).\n\n` +
        'CI rebuilds every changed target from scratch and fails on any compiler warning; a local incremental\n' +
        'build hides the warnings of files it compiled earlier. Do NOT start the check yourself: tell the user the\n' +
        'push is blocked and wait. Run the pre-pr-check skill only when the user explicitly asks to prepare a PR.\n\n' +
        'Only the user can skip it (KRATE_ALLOW_UNCHECKED_PUSH=1 in Claude Code\'s environment).\n');
    process.exit(2);
})();
