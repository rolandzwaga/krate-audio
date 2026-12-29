#!/usr/bin/env node
// ==============================================================================
// guard-ci-gates.js  —  PreToolUse hook (Bash, PowerShell)
// ==============================================================================
// Runs the cheap, deterministic CI gates before `git commit` and blocks when any
// of them fails. Every check here costs milliseconds locally and a full CI
// round-trip (~7-40 min) to discover remotely, and NONE of them is exercised by
// a local build, test run, pluginval pass or clang-tidy sweep. That gap is the
// whole reason this hook exists -- a completely green local workflow has twice
// pushed a branch that CI rejected on the first job:
//
//   1. symbols.json (the ODR index) left stale after adding/renaming types.
//   2. A phaser/flanger test pinning a DSP render with a bit-exact digest over
//      raw float bits, which cannot pass on GCC or Apple Clang no matter what.
//
// Keep GENERATORS and LINTS in step with the "Generated Artifacts In Sync" and
// lint steps in .github/workflows/ci.yml. A gate added to CI but not here is a
// gate that only fires after push.
//
// Only runs --check / read-only forms, never writes. Reads the PreToolUse JSON
// envelope on stdin; exit 2 blocks. Fails open on any parse/IO/spawn problem so
// the hook can never wedge the session.
// ==============================================================================
'use strict';

const { execFileSync } = require('child_process');
const fs = require('fs');
const path = require('path');
const { commitRoot, commitDir } = require('./commit-target');

// Generators whose output CI compares against the committed copy.
const GENERATORS = [
    { script: 'gen-repo-map.js', artifact: 'specs/_architecture_/repo-map.json' },
    { script: 'gen-symbols.js', artifact: 'specs/_architecture_/symbols.json' },
    { script: 'gen-specs-index.js', artifact: 'specs/INDEX.md' },
];

// Deterministic architecture-invariant lints (prose rules turned into checks).
const LINTS = [
    { script: 'lint-layers.js', what: 'DSP layer-dependency violation' },
    { script: 'lint-odr.js', what: 'duplicate symbol (ODR hazard)' },
    { script: 'lint-arch-guarded-includes.js', what: 'arch-guarded krate include' },
    { script: 'lint-float-bit-goldens.js', what: 'bit-exact float golden digest' },
    { script: 'lint-midi-timing-goldens.js', what: 'byte-exact MIDI timing golden' },
    { script: 'lint-platform-type-literals.js', what: 'hardcoded platform-type constant in a test' },
    { script: 'lint-allocation-operator-overrides.js', what: 'hand-rolled global operator new/delete' },
    { script: 'lint-simd-aligned-loadstore.js', what: 'aligned hn::Load/Store (faults on AVX-512 runners)' },
    { script: 'lint-plugin-roster.js', what: 'plugin missing from a CI/tooling roster' },
    { script: 'lint-serial-test-runs.js', what: 'serial test run in agent instructions (use tools/run-gate.js)' },
    { script: 'lint-wallclock-tags.js', what: 'wall-clock-asserting test case without [wallclock]' },
    { script: 'wrap-test-unity.js', args: ['--check', 'dsp/tests', 'plugins'], what: 'test file not wrapped for the unity build (node tools/wrap-test-unity.js --write <file>)' },
    { script: 'lint-tidy-scope.js', args: ['--self-test'], what: 'clang-tidy scope lint self-test' },
    { script: 'lint-tidy-scope.js', what: 'whole-target clang-tidy (-Full) in agent instructions without a tidy-full-ok reason' },
    { script: 'tidy-changed-files.js', args: ['--self-test'], what: 'clang-tidy changed-file selector self-test' },
    { script: 'lint-test-scope.js', args: ['--self-test'], what: 'test scope lint self-test' },
    { script: 'lint-test-scope.js', what: 'whole-suite test run in agent instructions without a gate-all-ok reason' },
    { script: 'lint-serial-test-runs.js', args: ['--self-test'], what: 'serial-test-run lint self-test' },
    { script: 'lint-plugin-editor-baseline.js', args: ['--self-test'], what: 'plugin editor baseline lint self-test (zoom rules)' },
    { script: 'lint-plugin-editor-baseline.js', what: 'plugin editor missing a shared view (update banner, check button, version label) or zoom wiring' },
    { script: 'lint-plugin-editor-windows.js', args: ['--self-test'], what: 'plugin editor windows lint self-test' },
    { script: 'lint-plugin-editor-windows.js', what: 'a view, watcher, timer or static that two editor windows or two plugin instances share, or a stale baseline entry' },
    { script: 'lint-plugin-state-paths.js', args: ['--self-test'], what: 'plugin state paths lint self-test' },
    { script: 'lint-plugin-state-paths.js', what: 'plugin with a second state writer, reader or apply path (preset save/load, generator), or a stale baseline entry' },
    { script: 'lint-process-allocation-probe.js', args: ['--self-test'], what: 'process allocation probe lint self-test' },
    { script: 'lint-process-allocation-probe.js', what: 'plugin whose tests do not run the process() allocation probe' },
    { script: 'lint-audio-thread-allocations.js', args: ['--self-test'], what: 'audio-thread allocation lint self-test' },
    { script: 'lint-audio-thread-allocations.js', what: 'allocation, lock, throw, I/O or an allocating prepare() on the audio path (process() reach), or a stale baseline entry' },
    { script: 'lint-float-recursive-state.js', args: ['--self-test'], what: 'float recursive-state lint self-test' },
    { script: 'lint-float-recursive-state.js', what: 'float recursive per-sample DSP state (make it double, dsp/CLAUDE.md), or a stale baseline entry' },
    { script: 'lint-block-rate-probe.js', args: ['--self-test'], what: 'block-rate probe lint self-test' },
    { script: 'lint-block-rate-probe.js', what: 'plugin whose tests do not run the block-size / sample-rate probe, a grown or stale block-rate baseline, or a host-block read outside plugins/shared/src/processor' },
    { script: 'lint-option-menu-popup.js', args: ['--self-test'], what: 'option menu popup lint self-test' },
    { script: 'lint-option-menu-popup.js', what: 'COptionMenu popup that reads its pick after popup() returns (lost on Linux)' },
    { script: 'lint-presentation-api-guard.js', args: ['--self-test'], what: 'presentation guard lint self-test' },
    { script: 'lint-presentation-api-guard.js', what: 'KRATE_PRESENTATION_API outside controller or editor code (FR-113)' },
    { script: 'lint-plugin-presentation.js', args: ['--self-test'], what: 'plugin presentation lint self-test' },
    { script: 'lint-plugin-presentation.js', what: 'plugin whose tests do not run the presentation conformance probe, or a stale entry in its list' },
    { script: 'lint-demo-no-ai.js', args: ['--self-test'], what: 'Krate Demo "no AI inside" check self-test (demo-ci.yml)' },
    { script: 'lint-demo-no-ai.js', what: 'Krate Demo model, speech or MCP dependency, or a network call in the application' },
    { script: 'lint-demo-plugin-names.js', args: ['--self-test'], what: 'Krate Demo plugin-name check self-test (demo-ci.yml)' },
    { script: 'lint-demo-plugin-names.js', what: 'a plugin name in a general Krate Demo orchestrator file' },
    { script: '../apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs', what: 'a v0 identifier of the Presentation API in a live tree (ci.yml)' },
    { script: 'lint-actions-cache-budget.js', args: ['--self-test'], what: 'actions cache budget lint self-test' },
    { script: 'lint-actions-cache-budget.js', what: 'Actions cache step without a cache-budget note, or Rust target dirs cached (one shared 10 GB pool)' },
    { script: 'check-au-plist.js', what: 'AUv2 plist template missing or its version not version.json (a bump needs a CMake configure to regenerate it)' },
    { script: 'lint-nonfinite-symbols.js', what: 'std::isnan/isinf/isfinite or a non-finite constant in fast-math DSP code' },
    { script: 'lint-finite-bitmask.js', what: 'hand-written finiteness bitmask (Apple clang folds it)' },
    { script: 'lint-ieee-flag-sets.js', what: '-fno-fast-math without -ffp-contract=off on the same CMake line' },
    { script: 'lint-apple-globals.js', what: 'identifier that compiles everywhere except macOS (MAC macro, MacTypes globals)' },
    { script: 'lint-musical-time-truncation.js', args: ['--self-test'], what: 'musical-time truncation lint self-test' },
    { script: 'lint-musical-time-truncation.js', what: 'truncating cast of ppq / projectTimeMusic / stepFraction (use std::llround)' },
    { script: 'lint-unordered-serialization.js', args: ['--self-test'], what: 'unordered-serialization lint self-test' },
    { script: 'lint-unordered-serialization.js', what: 'serializer iterating a std::unordered_map/set (platform-dependent bytes)' },
    { script: 'lint-allocation-probes.js', args: ['--self-test'], what: 'allocation-probe lint self-test' },
    { script: 'lint-allocation-probes.js', what: 'allocation probe the optimiser may elide (use TestHelpers::allocateObservably)' },
    { script: 'lint-ci-runner-pins.js', args: ['--self-test'], what: 'CI runner pin lint self-test' },
    { script: 'lint-ci-runner-pins.js', what: 'CI job building/testing on a floating ubuntu-latest / windows-latest image' },
    { script: 'lint-manager-version.js', what: 'Krate Manager version drift (manager-ci.yml)' },
    { script: 'lint-released-ports.js', args: ['--self-test'], what: 'released-port lint self-test' },
    { script: 'lint-released-ports.js', what: 'socket released after its URL/port was taken (port reuse race)' },
    { script: 'lint-gate-mirrors-ci.js', args: ['--self-test'], what: 'gate-mirrors-CI lint self-test' },
    { script: 'lint-gate-mirrors-ci.js', what: 'a workflow check this commit gate does not run' },
    { script: 'check-build-warnings.js', args: ['--self-test'], what: 'build-warning checker self-test (ci.yml runs it on every build log)' },
    { script: 'check-presentation-absent.js', args: ['--self-test'], what: 'presentation bundle check self-test (ci.yml runs it on the build-windows bundles)' },
    { script: 'nightly-change-gate.js', args: ['--self-test'], what: 'nightly change-gate self-test (the valgrind / long-tests / sanitizer nightlies run it)' },
    { script: 'lint-nightly-change-gate.js', args: ['--self-test'], what: 'nightly change-gate lint self-test' },
    { script: 'lint-nightly-change-gate.js', what: 'scheduled build/test workflow not gated by tools/nightly-change-gate.js' },
    { script: 'tsan-scope.js', args: ['--self-test'], what: 'TSan scope self-test (tsan-nightly.yml runs it)' },
    { script: 'tsan-scope.js', args: ['--check'], what: 'threaded test file in no executable (the TSan nightly cannot run it)' },
    { script: 'lint-workflow-triggers.js', args: ['--self-test'], what: 'workflow-trigger lint self-test' },
    { script: 'lint-workflow-triggers.js', what: 'workflow run twice per PR commit, without a concurrency group, or cancelling its own callers' },
    { script: 'lint-artifact-names.js', args: ['--self-test'], what: 'artifact-name lint self-test' },
    { script: 'lint-artifact-names.js', what: 'artifact name without the plugin in a workflow that "Release all" calls once per plugin' },
    { script: 'check-preset-owner.js', args: ['--self-test'], what: 'preset owner check self-test (release.yml runs it before packaging)' },
    { script: 'lint-site-seo.js', args: ['--self-test'], what: 'krateaudio.com SEO lint self-test (site.yml)' },
    { script: 'lint-site-seo.js', what: 'a krateaudio.com page without its title, description, canonical, social card or sitemap entry' },
];

// Node test suites of the other workflows (2026-11-13: an action-pin commit edited .github/workflows/*.yml and the PR
// failed instantly in feed-tools.yml's node --test, which no gate above runs). A suite runs only when a staged path
// matches the workflow's own on.push.paths filter, read from the workflow file, so the hook triggers exactly when CI
// does (the feed-contract suite costs ~25 s).
// `deps`: directories whose untracked node_modules the suite requires (ajv etc.); an exported staged tree gets a link to
// the checkout's copy.
const NODE_SUITES = [
    { workflow: 'feed-tools.yml', cwd: '.', deps: ['tools/feed-contract'],
      args: ['--test', '--test-reporter=dot', 'tools/feed-contract/tests/*.test.js'] },
    { workflow: 'manager-ci.yml', cwd: 'apps/krate-manager', deps: ['apps/krate-manager'],
      args: ['--test', '--test-reporter=dot', 'scripts/*.test.js'] },
    { workflow: 'site.yml', cwd: '.', deps: [],
      args: ['--test', '--test-reporter=dot', 'tools/site/tests/*.test.js'] },
    { workflow: 'demo-ci.yml', cwd: 'apps/krate-demo', deps: ['apps/krate-demo'],
      args: ['--test', '--test-reporter=dot', 'contracts/project/*.test.mjs', 'contracts/host-protocol/*.test.mjs',
          'contracts/host-session/*.test.mjs', 'contracts/plugin-metadata/*.test.mjs',
          'contracts/midi-pattern/*.test.mjs', 'contracts/demo-file/*.test.mjs',
          'contracts/validation-report/*.test.mjs', 'contracts/catalog/*.test.mjs', 'contracts/capture/*.test.mjs',
          'contracts/execution/*.test.mjs', 'contracts/narration/*.test.mjs',
          'contracts/assembly/*.test.mjs'] },
    { workflow: 'demo-ci.yml', cwd: '.', deps: ['apps/krate-demo/contracts'],
      args: ['--test', '--test-reporter=dot', 'apps/krate-demo/contracts/presentation/*.test.mjs'] },
    { workflow: 'demo-ci.yml', cwd: '.', deps: [],
      args: ['--test', '--test-reporter=dot', 'apps/krate-demo/host/tests/*.test.mjs'] },
    // A one-file glob: lint-gate-mirrors-ci.js mirrors only a quoted glob that holds a `*` (its gateMirrors()).
    { workflow: 'demo-ci.yml', cwd: '.', deps: [],
      args: ['--test', '--test-reporter=dot', 'apps/krate-demo/fixture-plugin/tests/fixture-isolation*.test.mjs'] },
];

// rustfmt checks of the workflows (2026-11-14: a harness edit passed clippy and every test locally, then manager-ci.yml's
// `cargo fmt --check` went red on main: nothing ran rustfmt before the commit). Same trigger as NODE_SUITES: a staged
// path under the workflow's on.push.paths. rustfmt needs no build (~1 s). tools/lint-gate-mirrors-ci.js requires one
// entry here per `cargo fmt ... --check` a workflow runs, with the same arguments.
const CARGO_FMT = [
    { workflow: 'manager-ci.yml', cwd: 'apps/krate-manager', args: ['fmt', '--all', '--check'] },
    { workflow: 'manager-ci.yml', cwd: 'apps/krate-manager',
      args: ['fmt', '--check', '--manifest-path', 'tests/fixtures/updater-refusals/Cargo.toml'] },
];

/// Run a cargo fmt check; return its diff tail, or null when it passed or cargo could not be run.
function runCargoFmt(dir, check) {
    try {
        execFileSync('cargo', check.args, { cwd: path.join(dir, check.cwd), stdio: 'pipe', timeout: 120000 });
        return null;
    } catch (err) {
        if (typeof err.status !== 'number' || err.status === 0) return null;
        const out = `${err.stdout || ''}${err.stderr || ''}`.toString().trim().split(/\r?\n/);
        return out.slice(-40).join('\n') || `cargo ${check.args.join(' ')} exited ${err.status}`;
    }
}

/// Links <root>/<dep>/node_modules into an exported tree; returns the links made (removed before the tree is).
function linkNodeModules(root, dir, suites) {
    const links = [];
    if (path.resolve(dir) === path.resolve(root)) return links;
    for (const dep of new Set(suites.flatMap((s) => s.deps))) {
        const target = path.join(root, dep, 'node_modules');
        const link = path.join(dir, dep, 'node_modules');
        if (!fs.existsSync(target) || fs.existsSync(link)) continue;
        try {
            fs.symlinkSync(target, link, 'junction');
            links.push(link);
        } catch { /* the suite then reports the missing module itself */ }
    }
    return links;
}

/// The `- '<glob>'` entries of on.push.paths in a workflow, as regexes (empty when there are none).
function pushPathFilters(root, workflow) {
    let lines;
    try {
        lines = fs.readFileSync(path.join(root, '.github', 'workflows', workflow), 'utf8').split(/\r?\n/);
    } catch {
        return [];
    }
    const out = [];
    let inOn = false, inPush = false, inPaths = false;
    for (const line of lines) {
        if (/^\S/.test(line)) { inOn = /^on:/.test(line); inPush = inPaths = false; continue; }
        if (!inOn) continue;
        if (/^ {2}\S/.test(line)) { inPush = /^ {2}push:/.test(line); inPaths = false; continue; }
        if (!inPush) continue;
        if (/^ {4}\S/.test(line)) { inPaths = /^ {4}paths:/.test(line); continue; }
        const m = inPaths && /^ {6}- '([^']+)'/.exec(line);
        if (!m) continue;
        const re = m[1].replace(/[.+?^${}()|[\]\\]/g, '\\$&').replace(/\*\*/g, '\0').replace(/\*/g, '[^/]*').replace(/\0/g, '.*');
        out.push(new RegExp(`^${re}$`));
    }
    return out;
}

function stagedPaths(root) {
    try {
        return execFileSync('git', ['diff', '--cached', '--name-only'], { cwd: root, maxBuffer: 64 << 20 })
            .toString().split(/\r?\n/).filter(Boolean);
    } catch {
        return [];
    }
}

/// Run a node --test suite; return its failure tail, or null when it passed or could not be run.
function runNodeSuite(dir, suite) {
    try {
        execFileSync(process.execPath, suite.args, { cwd: path.join(dir, suite.cwd), stdio: 'pipe', timeout: 240000 });
        return null;
    } catch (err) {
        if (typeof err.status !== 'number' || err.status === 0) return null;
        const out = `${err.stdout || ''}${err.stderr || ''}`.toString().trim().split(/\r?\n/);
        return out.slice(-40).join('\n') || `node ${suite.args.join(' ')} exited ${err.status}`;
    }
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

function repoRoot() {
    // hook lives at <root>/tools/hooks/guard-ci-gates.js
    return path.resolve(__dirname, '..', '..');
}

/// The tree the gates judge: what is being COMMITTED. With unstaged edits or untracked files in the working tree
/// (an active phase's work in progress), the generators would index files that are not in the commit and block it
/// for them (2026-10-26: Profundum Phase 14's untracked header made symbols.json "stale" for an unrelated tooling
/// commit). Then the gates run on an export of the index instead; specs/**/evidence and artifacts are left out
/// (228 MB of 295, and no generator or lint reads them). A clean tree runs in place.
function stagedTree(root) {
    const inPlace = { dir: root, cleanup: () => {} };
    let status;
    try {
        status = execFileSync('git', ['status', '--porcelain', '--untracked-files=all'], { cwd: root, maxBuffer: 64 << 20 }).toString();
    } catch {
        return inPlace;
    }
    const dirty = status.split(/\r?\n/).some((l) => l.length > 3 && (l.startsWith('??') || l[1] !== ' '));
    if (!dirty) return inPlace;
    try {
        const base = fs.existsSync('F:/tmp') ? 'F:/tmp' : require('os').tmpdir();
        const dir = fs.mkdtempSync(path.join(base, 'ci-gate-index-'));
        const entries = execFileSync('git', ['ls-files', '-s', '-z'], { cwd: root, maxBuffer: 64 << 20 }).toString().split('\0');
        const files = entries
            .filter((e) => e && !e.startsWith('160000 '))               // submodules (extern/vst3sdk) have no blob
            .map((e) => e.slice(e.indexOf('\t') + 1))
            .filter((f) => !/^specs\/.*\/(evidence|artifacts)\//.test(f));
        execFileSync('git', ['checkout-index', '-z', '--stdin', `--prefix=${dir.replace(/\\/g, '/')}/`],
            { cwd: root, input: files.join('\0'), maxBuffer: 64 << 20, timeout: 120000 });
        return { dir, cleanup: () => fs.rmSync(dir, { recursive: true, force: true }) };
    } catch {
        return inPlace;
    }
}

/// True when the command runs a real `git commit`: `commit` is the git subcommand after the global options, not any
/// word on the line (`git add .claude/workflows/pre-commit-audit.js` was blocked as a commit, 2026-10-26). Parsed
/// as shell words, so a quoted `git -C "<dir with a space>" commit` counts and `git log --grep commit` does not.
function isGitCommit(cmd) {
    return commitDir(cmd, repoRoot()) !== null;
}

/// Run a tools/ script and return its failure output, or null when it passed or
/// could not be run at all (which must never block).
function runGate(root, script, args, env) {
    const scriptPath = path.join(root, 'tools', script);
    if (!fs.existsSync(scriptPath)) return null; // script removed -> nothing to check

    try {
        execFileSync(process.execPath, [scriptPath, ...args], {
            cwd: root,
            stdio: 'pipe',
            timeout: 120000,
            env: env || process.env,
        });
        return null;
    } catch (err) {
        // A non-zero exit means the gate failed. Anything else (spawn failure,
        // timeout) is a hook problem, not a repo problem -- do not block on it.
        if (typeof err.status !== 'number' || err.status === 0) return null;
        const out = `${err.stdout || ''}${err.stderr || ''}`.toString().trim();
        return out || `${script} exited ${err.status}`;
    }
}

/// Runs every gate on root's staged tree; `staged` (the changed paths) decides which workflow suites run.
/// Returns the failure report, or null when every gate passed.
function runAllGates(root, staged) {
    const triggered = (s) => {
        const filters = pushPathFilters(root, s.workflow);
        return staged.some((p) => filters.some((re) => re.test(p)));
    };
    const suites = NODE_SUITES.filter(triggered);
    const fmtChecks = CARGO_FMT.filter(triggered);
    const tree = stagedTree(root);
    const stale = [];
    const lintFailures = [];
    const suiteFailures = [];
    const fmtFailures = [];
    const links = linkNodeModules(root, tree.dir, suites);

    try {
        for (const { script, artifact } of GENERATORS) {
            if (runGate(tree.dir, script, ['--check']) !== null) stale.push({ script, artifact });
        }
        // An exported tree has no .git; lints that list files with `git ls-files` (lint-ieee-flag-sets) read the
        // checkout's index through GIT_DIR, which names exactly the exported (staged) files. Lints only.
        let lintEnv;
        if (path.resolve(tree.dir) !== path.resolve(root)) {
            try {
                const gitDir = execFileSync('git', ['rev-parse', '--absolute-git-dir'], { cwd: root }).toString().trim();
                lintEnv = { ...process.env, GIT_DIR: gitDir, GIT_WORK_TREE: tree.dir };
            } catch { /* no git: the lint reports it */ }
        }
        for (const { script, args = [], what } of LINTS) {
            const out = runGate(tree.dir, script, args, lintEnv);
            if (out !== null) lintFailures.push({ script: [script, ...args].join(' '), what, out });
        }
        for (const suite of suites) {
            const out = runNodeSuite(tree.dir, suite);
            if (out !== null) suiteFailures.push({ suite, out });
        }
        for (const check of fmtChecks) {
            const out = runCargoFmt(tree.dir, check);
            if (out !== null) fmtFailures.push({ check, out });
        }
    } finally {
        // Unlink first: the tree's recursive delete must never reach the checkout's node_modules through a link.
        for (const link of links) {
            try { fs.unlinkSync(link); } catch { try { fs.rmdirSync(link); } catch { /* left for the tree cleanup */ } }
        }
        if (links.every((l) => !fs.existsSync(l))) tree.cleanup();
    }

    if (stale.length === 0 && lintFailures.length === 0 && suiteFailures.length === 0 && fmtFailures.length === 0) {
        return null;
    }

    let msg = '';

    if (stale.length > 0) {
        msg +=
            'Generated artifacts are stale ("Generated Artifacts In Sync" job).\n' +
            'Regenerate and stage them with this commit:\n\n' +
            stale.map((s) => `  ${s.artifact}  ->  node tools/${s.script}`).join('\n') +
            '\n\nsymbols.json goes stale whenever a class or struct is added, renamed\n' +
            'or removed under dsp/ or plugins/.\n\n';
    }

    for (const f of lintFailures) {
        msg += `Lint failed: ${f.what}  (node tools/${f.script})\n\n${f.out}\n\n`;
    }

    for (const f of suiteFailures) {
        msg += `${f.suite.workflow} node tests failed  (cd ${f.suite.cwd} && node ${f.suite.args.join(' ')})\n\n${f.out}\n\n`;
    }

    for (const f of fmtFailures) {
        const fix = f.check.args.filter((a) => a !== '--check').join(' ');
        msg += `${f.check.workflow} rustfmt check failed  (cd ${f.check.cwd} && cargo ${f.check.args.join(' ')}; ` +
               `fix: cargo ${fix})\n\n${f.out}\n\n`;
    }
    return msg;
}

// `node tools/hooks/guard-ci-gates.js --branch <base>`: the same gates on HEAD, with every path changed since <base>
// as the changed set (tools/pre-pr-check.js runs it before a PR). Exit 0 = green, 1 = a gate failed, 2 = usage.
if (process.argv[2] === '--branch') {
    const base = process.argv[3];
    if (!base) {
        console.log('usage: node tools/hooks/guard-ci-gates.js --branch <base-ref>');
        process.exit(2);
    }
    const root = repoRoot();
    let changed;
    try {
        changed = execFileSync('git', ['diff', '--name-only', `${base}...HEAD`], { cwd: root, maxBuffer: 64 << 20 })
            .toString().split(/\r?\n/).filter(Boolean);
    } catch (err) {
        console.log(`cannot diff ${base}...HEAD: ${err.message}`);
        process.exit(2);
    }
    const msg = runAllGates(root, changed);
    console.log(msg === null ? `commit gates green on HEAD (${changed.length} paths changed since ${base})` : msg);
    process.exit(msg === null ? 0 : 1);
}

(async () => {
    let payload;
    try {
        payload = JSON.parse(await readStdin());
    } catch {
        process.exit(0);
    }

    const cmd = (payload && payload.tool_input && payload.tool_input.command) || '';
    if (!cmd || !isGitCommit(cmd)) process.exit(0);

    // The worktree the command commits in, which need not be the one this hook was loaded from.
    const root = commitRoot(cmd, payload.cwd, repoRoot());
    const msg = runAllGates(root, stagedPaths(root));
    if (msg === null) process.exit(0);
    process.stderr.write(`BLOCKED: cheap CI gates fail on this tree, so the push will go red.\n\n${msg}`);
    process.exit(2);
})();
