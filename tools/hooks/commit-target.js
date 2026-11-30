#!/usr/bin/env node
// ==============================================================================
// commit-target.js  —  which checkout a `git commit` command commits in
// ==============================================================================
// The commit hooks (guard-ci-gates.js, guard-portability.js, guard-changelog.js) are loaded from the session's
// project directory, but a command can commit in another git worktree of the same repository
// (`cd /f/projects/iterum-laneb && git commit ...`, `git -C <dir> commit ...`). Judged by the hook's own checkout,
// such a commit was blocked for the other tree's staged work (2026-11-26: lane B's T6.6 commit was blocked by lane
// A's stale symbols.json and lane A's GCC error). commitRoot() returns the top level of the worktree the commit
// runs in, so the hooks judge, and run the tools of, the tree being committed.
//
//   node tools/hooks/commit-target.js --self-test
// ==============================================================================
'use strict';

const { execFileSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

/// The command's simple commands, as shell words, in order. Splits on && || ; | & ( ) and newlines outside quotes.
/// A command substitution `$( ... )` stays inside its word: a cd in it does not move the commands after it.
function segments(cmd) {
    const segs = [[]];
    let word = null; // null: no word in progress
    const endWord = () => {
        if (word !== null) segs[segs.length - 1].push(word);
        word = null;
    };
    for (let i = 0; i < cmd.length; ++i) {
        const c = cmd[i];
        if (c === "'") {
            const end = cmd.indexOf("'", i + 1);
            const stop = end < 0 ? cmd.length : end;
            word = (word ?? '') + cmd.slice(i + 1, stop);
            i = stop;
        } else if (c === '"') {
            let s = '';
            let j = i + 1;
            for (; j < cmd.length && cmd[j] !== '"'; ++j) {
                if (cmd[j] === '\\' && '"\\$`'.includes(cmd[j + 1] ?? '')) ++j;
                s += cmd[j] ?? '';
            }
            word = (word ?? '') + s;
            i = j;
        } else if (c === '\\' && i + 1 < cmd.length && /[\s"'$`\\&|;()]/.test(cmd[i + 1])) {
            // A bash escape. Before any other character a backslash is literal: an unquoted Windows path
            // (git -C C:\x\lane commit) through the PowerShell tool.
            word = (word ?? '') + cmd[++i];
        } else if (c === '$' && cmd[i + 1] === '(') {
            let depth = 0;
            let j = i + 1;
            for (; j < cmd.length; ++j) {
                if (cmd[j] === '(') ++depth;
                else if (cmd[j] === ')' && --depth === 0) break;
            }
            word = (word ?? '') + cmd.slice(i, j + 1);
            i = j;
        } else if ('&|;()\r\n'.includes(c)) {
            endWord();
            if (segs[segs.length - 1].length) segs.push([]);
        } else if (/\s/.test(c)) {
            endWord();
        } else {
            word = (word ?? '') + c;
        }
    }
    endWord();
    return segs.filter((s) => s.length);
}

/// The directory the first `git ... commit` in cmd runs in, or null when cmd runs no git commit.
function commitDir(cmd, startDir, opts = {}) {
    return commandDir(cmd, startDir, opts, { git: (sub) => sub === 'commit' });
}

/// The directory the first matching command in cmd runs in, or null when none matches. match.git(subcommand, rest)
/// judges a `git [options] <subcommand> <rest...>`; match.gh(words) a `gh <words...>`.
function commandDir(cmd, startDir, opts = {}, match = {}) {
    const platform = opts.platform || process.platform;
    const p = platform === 'win32' ? path.win32 : path.posix;
    const home = opts.home || os.homedir();
    const resolve = (cwd, d) => {
        if (d === '~' || d.startsWith('~/')) d = home + d.slice(1);
        // Git Bash spells F:/x as /f/x.
        const drive = platform === 'win32' && /^\/([a-zA-Z])(\/.*)?$/.exec(d);
        if (drive) d = `${drive[1].toUpperCase()}:${drive[2] || '/'}`;
        return p.resolve(cwd, d);
    };
    let cwd = startDir;
    for (const words of segments(cmd)) {
        let i = 0;
        while (words[i] === '{' || words[i] === '}') ++i; // brace groups
        if (words[i] === 'env') ++i;
        let workTree = null;
        for (; i < words.length && /^[A-Za-z_]\w*=/.test(words[i]); ++i) { // VAR=value prefixes
            if (words[i].startsWith('GIT_WORK_TREE=')) workTree = words[i].slice('GIT_WORK_TREE='.length);
        }
        const head = words[i];
        // bash cd / pushd and the PowerShell forms (a command can come through either shell tool).
        if (head && /^(cd|pushd|chdir|sl|Set-Location|Push-Location)$/i.test(head)) {
            const d = words.slice(i + 1).find((w) => !w.startsWith('-'));
            cwd = resolve(cwd, d ?? home);
            continue;
        }
        const tool = head && p.basename(head.replace(/\\/g, '/'));
        if (match.gh && tool && /^gh(\.exe)?$/i.test(tool)) {
            if (match.gh(words.slice(i + 1))) return cwd;
            continue;
        }
        if (!match.git || !tool || !/^git(\.exe)?$/i.test(tool)) continue;
        let dir = cwd;
        for (let j = i + 1; j < words.length; ++j) {
            const w = words[j];
            if (w === '-C') dir = resolve(dir, words[++j] ?? '.');
            else if (w === '--work-tree') workTree = words[++j] ?? null;
            else if (w.startsWith('--work-tree=')) workTree = w.slice('--work-tree='.length);
            else if (w === '-c' || w === '--git-dir' || w === '--namespace') ++j;
            else if (w.startsWith('-')) continue;
            else if (match.git(w, words.slice(j + 1))) return workTree ? resolve(dir, workTree) : dir;
            else break;
        }
    }
    return null;
}

/// Top level of the worktree a `git commit` command commits in. Starts from the session cwd (payloadCwd), follows
/// `cd` / `pushd` / `Set-Location`, `git -C` and `--work-tree` / `GIT_WORK_TREE=`, and falls back to fallbackRoot
/// (the hook's own checkout) when that is not a git tree.
function commitRoot(cmd, payloadCwd, fallbackRoot) {
    const start = payloadCwd && fs.existsSync(payloadCwd) ? payloadCwd : fallbackRoot;
    const dir = commitDir(cmd, start) || start;
    try {
        const top = execFileSync('git', ['rev-parse', '--show-toplevel'], { cwd: dir, stdio: ['ignore', 'pipe', 'ignore'] })
            .toString().trim();
        return top || fallbackRoot;
    } catch {
        return fallbackRoot;
    }
}

function selfTest() {
    const win = { platform: 'win32', home: 'C:/Users/u' };
    const start = 'F:/projects/iterum';
    const cases = [
        ['git commit -m x', start, win, 'F:/projects/iterum'],
        ['cd /f/projects/iterum-laneb && git commit -F m.txt', start, win, 'F:/projects/iterum-laneb'],
        ['git -C F:/projects/iterum-laneb commit -F m', start, win, 'F:/projects/iterum-laneb'],
        ['cd /f/projects/iterum-laneb && git -C sub commit', start, win, 'F:/projects/iterum-laneb/sub'],
        ['(cd "F:/projects/iterum laneb" && git commit)', start, win, 'F:/projects/iterum laneb'],
        ['cd /f/projects/iterum-laneb; git status; git commit -F x', start, win, 'F:/projects/iterum-laneb'],
        ['"/c/Program Files/Git/cmd/git.exe" -C F:/w commit', start, win, 'F:/w'],
        ['GIT_EDITOR=true git -c core.x=y commit', start, win, 'F:/projects/iterum'],
        ['cd ~/repo && git commit', start, win, 'C:/Users/u/repo'],
        ['git -C ../iterum-laneb commit', start, win, 'F:/projects/iterum-laneb'],
        ['git commit -m "cd /f/other && x"', start, win, 'F:/projects/iterum'],
        ['git -C /f/projects/iterum-laneb log --oneline -1', start, win, null],
        ['cd /f/projects/a && git add x', start, win, null],
        ['echo "cd /f/x && git commit"', start, win, null],
        ['cd /f/x && git commit', '/home/u/r', { platform: 'linux', home: '/home/u' }, '/f/x'],
        ['cd sub && git commit', '/home/u/r', { platform: 'linux', home: '/home/u' }, '/home/u/r/sub'],
    ];
    const norm = (d) => (d === null ? null : d.replace(/\\/g, '/'));
    let failed = 0;
    for (const [cmd, dir, opts, want] of cases) {
        const got = norm(commitDir(cmd, dir, opts));
        if (got !== want) {
            ++failed;
            console.log(`self-test FAIL: ${cmd}\n  want ${want}, got ${got}`);
        }
    }
    console.log(failed ? `commit-target self-test: ${failed} FAILED` : `commit-target self-test: ${cases.length} cases OK`);
    process.exit(failed ? 1 : 0);
}

module.exports = { commitRoot, commitDir, commandDir };

if (require.main === module && process.argv.includes('--self-test')) selfTest();
