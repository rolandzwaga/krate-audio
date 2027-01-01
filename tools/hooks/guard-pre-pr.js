#!/usr/bin/env node
// ==============================================================================
// guard-pre-pr.js  —  PreToolUse hook (Bash, PowerShell)
// ==============================================================================
// Blocks `gh pr create`, and a push straight to main, unless tools/pre-pr-check.js has passed on the exact commit.
// A push to any other branch is always allowed (user, 2027-01-01): it starts no CI, only a PR does.
//
// WHY: a PR was opened from a branch whose Windows build had compiler warnings nobody checked; CI's Windows leg
// ran ~1 h and then failed on tools/check-build-warnings.js (2026-11-29). A local incremental build does not
// print the warnings of files it compiled in an earlier run, so "it built" proves nothing. pre-pr-check.js
// builds incrementally (Windows, then Linux in WSL) and checks each tree's warning ledger, which keeps the warnings
// of earlier builds; it also runs the commit-gate lints and the bundle validator, and writes
// <git-dir>/krate-pre-pr.json. This hook reads that record: green and for HEAD, or the command is blocked.
//
// Not gated: dry runs (-n / --dry-run), deletions (--delete / -d / ":branch"). Override (the user only, never the
// agent): KRATE_ALLOW_UNCHECKED_PUSH=1 in Claude Code's environment. Fails open on any parse/IO/git problem.
//
//   node tools/hooks/guard-pre-pr.js --self-test
// ==============================================================================
'use strict';

const { execFileSync } = require('child_process');
const fs = require('fs');
const path = require('path');
const { commandDir } = require('./commit-target');

const RECORD = 'krate-pre-pr.json';

/// The branches a push sends commits to; null stands for the current branch (no refspec, or HEAD). [] = a dry run or a
/// deletion, ['main'] for --all / --mirror, which include main.
function pushTargets(rest) {
    if (rest.some((w) => ['-n', '--dry-run', '-d', '--delete'].includes(w))) return [];
    if (rest.some((w) => ['--all', '--branches', '--mirror'].includes(w))) return ['main'];
    const takesValue = ['-o', '--push-option', '--receive-pack', '--exec', '--repo'];
    const refspecs = rest.filter((w, i) => !w.startsWith('-') && !takesValue.includes(rest[i - 1])).slice(1);
    if (!refspecs.length) return [null];
    return refspecs.filter((r) => !/^\+?:/.test(r)).map((r) => {
        const target = r.replace(/^\+/, '').split(':').pop().replace(/^refs\/heads\//, '');
        return target === 'HEAD' || target === '@' ? null : target;
    });
}

/// Where a gated command runs, or null when nothing in `cmd` is gated: `gh pr create` (alias `new`), or a push to main.
/// branchOf(dir): the branch checked out there, asked only when a push names none.
function gatedDir(cmd, start, opts, branchOf) {
    const push = (test) => commandDir(cmd, start, opts, { git: (sub, rest) => sub === 'push' && pushTargets(rest).some(test) });
    const pr = commandDir(cmd, start, opts, { gh: (words) => words[0] === 'pr' && ['create', 'new'].includes(words[1]) });
    const toMain = pr ?? push((t) => t === 'main');
    if (toMain !== null) return toMain;
    const implicit = push((t) => t === null);
    return implicit !== null && branchOf(implicit) === 'main' ? implicit : null;
}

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

function currentBranch(dir) {
    try {
        return git(dir, ['rev-parse', '--abbrev-ref', 'HEAD']);
    } catch {
        return null;
    }
}

function selfTest() {
    const win = { platform: 'win32', home: 'C:/Users/u' };
    const start = 'F:/projects/iterum';
    // [command, checked-out branch, directory of the gated command or null]
    const cases = [
        ['gh pr create --title x --body-file b.md', 'feat/x', start],
        ['gh pr new', 'feat/x', start],
        ['git status; gh pr create', 'feat/x', start],
        ['git push origin feat/x && gh pr create', 'feat/x', start],
        ['git push origin feat/x\ngh pr create', 'feat/x', start],
        // A feature branch: always allowed.
        ['git push', 'feat/x', null],
        ['git push origin', 'feat/x', null],
        ['git push -u origin feature/ui-zoom', 'feature/ui-zoom', null],
        ['git push origin HEAD', 'feat/x', null],
        ['git push --force-with-lease', 'feat/x', null],
        ['git push origin feat/x', 'main', null],
        ['git push origin main:feat/x', 'main', null],
        ['git push origin feat/main', 'feat/main', null],
        ['cd /f/projects/iterum-laneb && git push origin HEAD', 'feat/x', null],
        // main: checked, however it is spelled.
        ['git push', 'main', start],
        ['git push -u origin HEAD', 'main', start],
        ['git push origin main', 'feat/x', start],
        ['git push origin +main', 'feat/x', start],
        ['git push origin feat/x:main', 'feat/x', start],
        ['git push origin HEAD:refs/heads/main', 'feat/x', start],
        ['git push origin feat/x main', 'feat/x', start],
        ['git push origin feat/x; git push origin main', 'feat/x', start],
        ['git push -o ci.skip origin main', 'feat/x', start],
        ['git push --all origin', 'feat/x', start],
        ['git -C F:/w push', 'main', 'F:/w'],
        ['cd /f/projects/iterum-laneb && git push origin main', 'feat/x', 'F:/projects/iterum-laneb'],
        // Nothing is sent, or no push at all.
        ['git push --delete origin main', 'main', null],
        ['git push -d origin old', 'main', null],
        ['git push origin :old', 'main', null],
        ['git push -n', 'main', null],
        ['git push --dry-run origin main', 'main', null],
        ['git status', 'main', null],
        ['git log --grep push', 'main', null],
        ['gh pr view 12', 'main', null],
        ['gh pr list', 'main', null],
        ['echo "git push"', 'main', null],
        ['git commit -m "then git push"', 'main', null],
        ['git add tools/hooks/guard-pre-pr.js', 'main', null],
    ];
    let failed = 0;
    const norm = (d) => (d === null ? null : d.replace(/\\/g, '/'));
    for (const [cmd, branch, want] of cases) {
        const got = norm(gatedDir(cmd, start, win, () => branch));
        if (got !== want) {
            ++failed;
            console.log(`self-test FAIL: ${cmd} (on ${branch})\n  want ${want}, got ${got}`);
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
    const total = cases.length + records.length + 1;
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

    const fallback = path.resolve(__dirname, '..', '..');
    const start = payload.cwd && fs.existsSync(payload.cwd) ? payload.cwd : fallback;
    const dir = gatedDir(cmd, start, {}, currentBranch);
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
        'command is blocked and wait. Run the pre-pr-check skill only when the user explicitly asks to prepare a PR.\n\n' +
        'Only the user can skip it (KRATE_ALLOW_UNCHECKED_PUSH=1 in Claude Code\'s environment).\n');
    process.exit(2);
})();
