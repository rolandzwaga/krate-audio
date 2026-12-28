// Tests for lane-w27-windows.mjs (specs/krate-demo-phase27 tasks.md T090; plan 3.9, 10 "W27"; SC-020).
// Run: node --test specs/krate-demo-phase27/evidence/lane-w27-windows.test.mjs
// Nothing here configures, builds, starts the check program, loads a plugin, shows a window or reads a system folder:
// main() gets planted steps, and the two listings are of a temporary folder below the phase's scratch root.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { abs, listing, OFF_TREE, PLUGINS, REPO_ROOT, requireLaneRecord, SCRATCH_DIR } from './lane-common.mjs';
import {
  configureArgs, expectedRuns, main, PARAMS, PROGRAM, programFiles, refusedCalls, RUN_LIMIT_MS, runProgram, verdict,
} from './lane-w27-windows.mjs';

const HEAD = 'a'.repeat(40);
const OPTION = 'VSTWORK_BUILD_TWO_WINDOW_CHECK';
const SYSTEM = 'C:/Common/VST3';
const PASS = 'TWO WINDOWS PASS';
const SWITCHES = {
  KRATE_PRESENTATION_API: 'OFF', VSTWORK_COPY_TO_VST3_FOLDER: 'OFF', VSTWORK_INSTALL_PRESETS: 'OFF', ENABLE_ASAN: 'OFF',
};
const cacheText = (switches) => Object.entries(switches).map(([name, value]) => `${name}:BOOL=${value}`).join('\r\n');

function tempFolder(t) {
  fs.mkdirSync(SCRATCH_DIR, { recursive: true });
  const dir = fs.mkdtempSync(path.join(SCRATCH_DIR, 'lane-w27-test-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

const valueOf = (args, name) => args[args.indexOf(name) + 1];

// What the check program answers when everything is right.
function answer(args) {
  if (args[0] === '--self-test') return { exitCode: 0, lastLine: 'self-test passed' };
  if (valueOf(args, '--tree') === abs(SYSTEM)) return { exitCode: 2, lastLine: 'TWO WINDOWS FAIL --tree lies in a system VST3 folder' };
  if (valueOf(args, '--bundle').includes('off-beside')) return { exitCode: 2, lastLine: 'TWO WINDOWS FAIL --bundle is not below --tree' };
  return { exitCode: 0, lastLine: PASS };
}

// A short name of one start of the program: "self-test", "refused system", "refused beside" or "vorago first".
function nameOf(args) {
  if (args[0] === '--self-test') return 'self-test';
  if (valueOf(args, '--tree') === abs(SYSTEM)) return 'refused system';
  if (valueOf(args, '--bundle').includes('off-beside')) return 'refused beside';
  return `${path.basename(valueOf(args, '--bundle'), '.vst3').toLowerCase()} ${valueOf(args, '--close')}`;
}

/**
 * Runs the lane with every step planted as it must be, except those in `change`'s result.
 * -> { exitCode, steps, lastLine, record, scratch, records }: record is null when no result.json was written.
 */
function runLane(t, change = () => ({}), argv = ['--user-agreed']) {
  const dir = tempFolder(t);
  const [system, scratch, records] = ['system', 'scratch', 'records'].map((name) => path.join(dir, name));
  fs.mkdirSync(system);
  fs.writeFileSync(path.join(system, 'installed.vst3'), 'x');
  const steps = [];
  const said = [];
  const seams = {
    records,
    scratch,
    say: (line) => said.push(line),
    busyMachine: () => null,
    requireCMake: () => {},
    headCommit: () => HEAD,
    phaseBase: () => 'b'.repeat(40),
    requireCommittedSources: () => {},
    requireLaneRecord: (name, head) => requireLaneRecord(name, head, () => ({ head: HEAD, passed: true })),
    readCache: () => cacheText({ ...SWITCHES, ...(steps.includes('configure') ? { [OPTION]: 'ON' } : {}) }),
    hashBinaries: () => ({ binaries: {}, missing: [] }),
    systemFolder: () => SYSTEM,
    listing: (file) => listing(file, { roots: [system] }),
    configure: () => { steps.push('configure'); return { exitCode: 0 }; },
    build: () => { steps.push('build'); return { exitCode: 0 }; },
    runProgram: (args) => { steps.push(nameOf(args)); return { error: null, seedUnchanged: true, ...answer(args) }; },
    programFiles: () => [],
  };
  const exitCode = main(argv, { ...seams, ...change({ seams, system, steps, records }) });
  const file = path.join(records, 'result.json');
  const record = fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null;
  return { exitCode, steps, lastLine: said.at(-1), record, scratch, records };
}

const ALL_RUNS = PLUGINS.flatMap(({ folder }) => [`${folder} first`, `${folder} second`]);
const BEFORE_WINDOWS = ['configure', 'build', 'self-test', 'refused beside', 'refused system'];

// Exit 2, nothing started, no record.
function assertRefused(t, change, pattern) {
  const run = runLane(t, change);
  assert.equal(run.exitCode, 2);
  assert.deepEqual(run.steps, []);
  assert.equal(run.record, null);
  assert.match(run.lastLine, /^lane-w27: refused: /);
  assert.match(run.lastLine, pattern);
}

// Exit 1 with exactly one failure that matches.
function assertRed(t, change, pattern) {
  const run = runLane(t, change);
  assert.equal(run.exitCode, 1);
  assert.equal(run.record.passed, false);
  assert.equal(run.record.failures.length, 1, run.record.failures.join(' | '));
  assert.match(run.record.failures[0], pattern);
  assert.match(run.lastLine, /^lane-w27: FAIL /);
  assert.equal(run.record.lastLine, run.lastLine);
  return run;
}

// The program answers `result` for the start called `name`, and as it must for every other.
const programGives = (name, result) => ({ seams }) => ({
  runProgram: (args, log) => ({ ...seams.runProgram(args, log), ...(nameOf(args) === name ? result : {}) }),
});

// ---- the user's yes ---------------------------------------------------------------------------------------------------

test('without --user-agreed: exit 2 and nothing is started, asked or written', (t) => {
  const error = t.mock.method(console, 'error', () => {});
  const started = () => assert.fail('started');
  const seams = Object.fromEntries(['busyMachine', 'requireCMake', 'headCommit', 'requireCommittedSources',
    'requireLaneRecord', 'readCache', 'hashBinaries', 'listing', 'configure', 'build', 'runProgram'].map((name) => [name, started]));
  for (const argv of [[], ['--only', 'vorago']]) assert.equal(main(argv, seams), 2);
  assert.match(error.mock.calls[0].arguments[0], /--user-agreed/);
});

test('an unknown argument or plugin is a usage error: exit 2, nothing started', (t) => {
  t.mock.method(console, 'error', () => {});
  const seams = { busyMachine: () => assert.fail('started') };
  for (const argv of [['--force'], ['--user-agreed', '--only'], ['--user-agreed', '--only', 'Vorago.vst3'], ['--user-agreed', 'vorago']]) {
    assert.equal(main(argv, seams), 2, argv.join(' '));
  }
});

// ---- the whole lane ---------------------------------------------------------------------------------------------------

test('18 passes are a pass: exit 0, the steps in order, the record and the last line', (t) => {
  const run = runLane(t);
  assert.equal(run.exitCode, 0, run.lastLine);
  assert.deepEqual(run.steps, [...BEFORE_WINDOWS, ...ALL_RUNS]);
  assert.match(run.lastLine, /^lane-w27: PASS 18 of 18 runs/);
  const { record } = run;
  assert.equal(record.head, HEAD);
  assert.equal(record.phaseBase, 'b'.repeat(40));
  assert.equal(record.passed, true);
  assert.equal(record.lastLine, run.lastLine);
  assert.deepEqual(record.failures, []);
  assert.ok(!Number.isNaN(Date.parse(record.userAgreedAt)));
  assert.equal(record.runs.length, 18);
  for (const { plugin, close, bundle, exitCode, lastLine } of record.runs) {
    assert.ok(ALL_RUNS.includes(`${plugin} ${close}`));
    assert.match(bundle, /^F:\/tmp\/krate-demo-phase27\/off\/VST3\/Release\/\w+\.vst3$/);
    assert.deepEqual([exitCode, lastLine], [0, PASS]);
  }
  assert.equal(record.listings.verdict, 'identical');
  assert.match(record.listings.before, /^[0-9a-f]{64}$/);
  assert.equal(record.listings.after, record.listings.before);
  assert.ok(!JSON.stringify(record).includes('installed.vst3'), 'a record names no entry of a system folder');
  assert.equal(fs.existsSync(run.scratch), false, 'the pictures and listings of a passed lane are deleted');
});

test('--only: two runs, no record, and the record of an earlier full run stays', (t) => {
  const planted = ({ records }) => {
    fs.mkdirSync(records);
    fs.writeFileSync(path.join(records, 'result.json'), '{"passed":false,"kept":true}');
    return {};
  };
  const run = runLane(t, planted, ['--only', 'vorago', '--user-agreed']);
  assert.equal(run.exitCode, 0, run.lastLine);
  assert.deepEqual(run.steps, [...BEFORE_WINDOWS, 'vorago first', 'vorago second']);
  assert.deepEqual(run.record, { passed: false, kept: true });
  assert.match(run.lastLine, /^lane-w27: ONLY vorago: 2 of 2 runs passed; no record/);

  const red = runLane(t, programGives('vorago second', { exitCode: 1, lastLine: 'TWO WINDOWS FAIL redraw' }), ['--user-agreed', '--only', 'vorago']);
  assert.equal(red.exitCode, 1);
  assert.equal(red.record, null);
  assert.match(red.lastLine, /^lane-w27: ONLY vorago: FAIL 1 of 2 runs passed; vorago, second closes first: .*redraw/);
});

// ---- refusals ---------------------------------------------------------------------------------------------------------

test('refused: a busy machine, no CMake, uncommitted code, no P27 record for HEAD', (t) => {
  const throws = (message) => () => { throw new Error(message); };
  const p27 = (read) => () => ({ requireLaneRecord: (name, head) => requireLaneRecord(name, head, read) });
  assertRefused(t, () => ({ busyMachine: () => 'cl.exe (pid 7)' }), /busy: cl\.exe \(pid 7\)/);
  assertRefused(t, () => ({ busyMachine: throws('process list unreadable') }), /process list unreadable/);
  assertRefused(t, () => ({ requireCMake: throws('cmake missing') }), /cmake missing/);
  assertRefused(t, () => ({ requireCommittedSources: throws('1 uncommitted source file(s)') }), /uncommitted/);
  assertRefused(t, p27(throws('ENOENT')), /run lane P27 first.*ENOENT/);
  assertRefused(t, p27(() => ({ head: HEAD, passed: false })), /run lane P27 first.*did not pass/);
  assertRefused(t, p27(() => ({ head: 'c'.repeat(40), passed: true })), /run lane P27 first.*HEAD/);
});

test('refused: an OFF tree with a switch that is ON, without a cache or without one of the bundles; no listing', (t) => {
  for (const name of Object.keys(SWITCHES)) {
    assertRefused(t, () => ({ readCache: () => cacheText({ ...SWITCHES, [name]: 'ON' }) }), new RegExp(`${name} is ON`));
  }
  assertRefused(t, () => ({ readCache: () => { throw new Error('ENOENT: CMakeCache.txt'); } }), /CMakeCache/);
  assertRefused(t, () => ({ hashBinaries: () => ({ binaries: {}, missing: ['off/Vorago.vst3'] }) }), /off\/Vorago\.vst3 missing/);
  assertRefused(t, () => ({ listing: () => ({ sha256: null, error: 'EPERM' }) }), /not listed.*EPERM/);
});

// ---- red before the first window --------------------------------------------------------------------------------------

test('red: a failed configure, a switch the configure changed, a failed build; the program is never started', (t) => {
  const planted = (cache) => ({ steps }) => ({
    readCache: () => cacheText({ ...SWITCHES, ...(steps.includes('configure') ? cache : {}) }),
  });
  const configure = assertRed(t, ({ seams }) => ({ configure: () => ({ ...seams.configure(), exitCode: 1 }) }), /configure.*exit 1/);
  assert.deepEqual(configure.steps, ['configure']);
  for (const [cache, pattern] of [
    [{ [OPTION]: 'OFF' }, /VSTWORK_BUILD_TWO_WINDOW_CHECK is OFF/],
    [{}, /VSTWORK_BUILD_TWO_WINDOW_CHECK is not set/],
    [{ [OPTION]: 'ON', VSTWORK_COPY_TO_VST3_FOLDER: 'ON' }, /VSTWORK_COPY_TO_VST3_FOLDER is ON/],
  ]) {
    assert.deepEqual(assertRed(t, planted(cache), pattern).steps, ['configure']);
  }
  const build = assertRed(t, ({ seams }) => ({ build: () => ({ ...seams.build(), exitCode: 1 }) }), /build.*exit 1/);
  assert.deepEqual(build.steps, ['configure', 'build']);
  assert.equal(build.record.listings.verdict, 'identical');
});

test('red: a failed self-test, or a call that is not refused with exit 2 and the right reason; no window is opened', (t) => {
  const red = (name, result, pattern) => {
    const run = assertRed(t, programGives(name, result), pattern);
    assert.equal(run.steps.at(-1), name);
    assert.deepEqual(run.record.runs, []);
  };
  red('self-test', { exitCode: 1, lastLine: 'x' }, /self-test: exit 1/);
  red('self-test', { exitCode: null, error: 'ETIMEDOUT' }, /self-test: .*ETIMEDOUT/);
  red('refused beside', { exitCode: 0, lastLine: PASS }, /beside --tree: exit 0/);
  red('refused beside', { exitCode: 1, lastLine: 'TWO WINDOWS FAIL --bundle is not below --tree' }, /beside --tree: exit 1/);
  red('refused beside', { lastLine: 'TWO WINDOWS FAIL --tree holds no CMakeCache.txt' }, /beside --tree: last line .*CMakeCache/);
  red('refused system', { lastLine: 'TWO WINDOWS FAIL --tree holds no CMakeCache.txt' }, /system folder: last line .*CMakeCache/);
  red('refused system', { lastLine: 'TWO WINDOWS FAIL --bundle is not below --tree' }, /system folder: last line .*not below/);
  red('refused system', { exitCode: 2, lastLine: 'usage: a system VST3 folder' }, /system folder: last line .*usage/);
});

// ---- red runs ---------------------------------------------------------------------------------------------------------

test('red: a crash, a timeout, a failed check, a pass that is not said, an update check; the other runs still happen', (t) => {
  for (const [result, pattern] of [
    [{ exitCode: 0xC0000005, lastLine: 'closed one' }, /innexus, second closes first: exit 3221225477/],
    [{ exitCode: 0xC0000005 }, /exit 3221225477/], // a crash after the last line, at the unloading
    [{ exitCode: null, error: 'spawnSync two_window_check.exe ETIMEDOUT', lastLine: '' }, /ETIMEDOUT/],
    [{ exitCode: 1, lastLine: 'TWO WINDOWS FAIL second window did not redraw' }, /did not redraw/],
    [{ lastLine: '' }, /last line ""/],
    [{ lastLine: 'TWO WINDOWS FAIL redraw' }, /last line "TWO WINDOWS FAIL redraw"/],
    [{ lastLine: 'not TWO WINDOWS PASS' }, /last line/],
    [{ lastLine: 'TWO WINDOWS PASSED?' }, /last line/],
    [{ seedUnchanged: false }, /update check/],
  ]) {
    const run = assertRed(t, programGives('innexus second', result), pattern);
    assert.match(run.record.failures[0], /^innexus, second closes first: /);
    assert.match(run.lastLine, /^lane-w27: FAIL 17 of 18 runs passed; /);
    assert.deepEqual(run.steps, [...BEFORE_WINDOWS, ...ALL_RUNS]);
    assert.equal(fs.existsSync(path.join(run.scratch, 'captures', 'innexus-second')), true, 'the pictures stay');
  }
});

test('verdict: 17 and one missing are red, also when another run is there twice or the bundle is not that of the tree', () => {
  const passed = expectedRuns().map((run) => ({ ...run, exitCode: 0, error: null, lastLine: PASS, seedUnchanged: true }));
  assert.deepEqual(verdict(passed), { passed: 18, required: 18, failures: [] });
  const missing = { passed: 17, required: 18, failures: ['profundum, second closes first: did not run'] };
  assert.deepEqual(verdict(passed.slice(0, 17)), missing);
  assert.deepEqual(verdict([...passed.slice(0, 17), passed[0]]), missing);
  assert.deepEqual(verdict([...passed.slice(0, 17), { ...passed[17], bundle: 'C:/Common/VST3/Profundum.vst3' }]), missing);
  assert.equal(verdict([]).failures.length, 18);
});

test('red: a step that throws ends the run and leaves a record', (t) => {
  const run = assertRed(t, ({ seams }) => ({
    runProgram: (args, log) => {
      if (nameOf(args) === 'ruinae first') throw new Error('planted');
      return seams.runProgram(args, log);
    },
  }), /planted/);
  assert.equal(run.record.runs.length, 4);
  assert.match(run.lastLine, /^lane-w27: FAIL 4 of 18 runs passed; planted/);
});

// ---- red after the runs -----------------------------------------------------------------------------------------------

test('red: the system folders changed, or were not listed afterwards; the record names no path', (t) => {
  const changed = assertRed(t, ({ seams, system }) => ({
    build: () => { fs.writeFileSync(path.join(system, 'new.vst3'), ''); return seams.build(); },
  }), /system folders: different: 1 added, 0 removed, 0 changed/);
  assert.ok(!JSON.stringify(changed.record).includes('new.vst3'));
  assertRed(t, ({ seams, steps }) => ({
    listing: (file) => (steps.length > 0 ? { sha256: null, error: 'EPERM' } : seams.listing(file)),
  }), /system folders: not comparable/);
});

test('red: a bundle holds a file of the check program', (t) => {
  assertRed(t, () => ({ programFiles: () => ['x/Vorago.vst3/Contents/two_window_check.exe'] }), /in a bundle: .*two_window_check\.exe/);
  const dir = tempFolder(t);
  const bundle = path.join(dir, 'Vorago.vst3');
  fs.mkdirSync(path.join(bundle, 'Contents', 'x86_64-win'), { recursive: true });
  fs.writeFileSync(path.join(bundle, 'Contents', 'x86_64-win', 'Vorago.vst3'), '');
  assert.deepEqual(programFiles([bundle]), []);
  fs.writeFileSync(path.join(bundle, 'Contents', 'Two_Window_Check.pdb'), '');
  assert.equal(programFiles([bundle]).length, 1);
  assert.throws(() => programFiles([path.join(dir, 'Gone.vst3')]), /ENOENT/);
});

// ---- the parts --------------------------------------------------------------------------------------------------------

test('PARAMS: plan 3.9\'s nine parameters, each with a control in the plugin\'s editor', () => {
  assert.deepEqual(PARAMS, {
    iterum: 1, disrumpo: 3841, ruinae: 0, innexus: 1, gradus: 4001, membrum: 320, seraphis: 0, vorago: 0, profundum: 200,
  });
  for (const { folder } of PLUGINS) {
    const uidesc = fs.readFileSync(abs(`plugins/${folder}/resources/editor.uidesc`), 'utf8');
    const tag = new RegExp(`<control-tag name="(\\w+)"\\s+tag="${PARAMS[folder]}"`).exec(uidesc);
    assert.ok(tag, `${folder}: no control tag ${PARAMS[folder]}`);
    assert.ok(uidesc.includes(`control-tag="${tag[1]}"`), `${folder}: no view with ${tag[1]}`);
  }
});

test('expectedRuns: nine plugins, two close orders, each bundle in the OFF tree', () => {
  const runs = expectedRuns();
  assert.deepEqual(runs.map(({ plugin, close }) => `${plugin} ${close}`), ALL_RUNS);
  assert.deepEqual(runs[1], { plugin: 'iterum', close: 'second', param: 1, bundle: `${OFF_TREE}/VST3/Release/Iterum.vst3` });
});

test('each run gets the tree, the bundle, the parameter, the order and a folder for its pictures that exists', (t) => {
  const seen = [];
  runLane(t, ({ seams }) => ({
    runProgram: (args, log) => {
      if (/ (first|second)$/.test(nameOf(args))) seen.push({ args, exists: fs.existsSync(valueOf(args, '--captures')) });
      return seams.runProgram(args, log);
    },
  }));
  assert.equal(seen.length, 18);
  assert.ok(seen.every(({ exists }) => exists));
  const { args } = seen[2];
  assert.deepEqual(args.slice(0, 8), ['--tree', abs(OFF_TREE), '--bundle', abs(`${OFF_TREE}/VST3/Release/Disrumpo.vst3`),
    '--param', '3841', '--close', 'first']);
  assert.equal(args[8], '--captures');
  assert.ok(path.isAbsolute(args[9]));
  assert.equal(new Set(seen.map(({ args: a }) => valueOf(a, '--captures'))).size, 18);
});

test('refusedCalls: neither names a bundle that exists, so a check that is missing still loads nothing', () => {
  const [beside, system] = refusedCalls(SYSTEM);
  assert.equal(beside.tree, OFF_TREE);
  assert.ok(beside.bundle.startsWith(`${OFF_TREE}-beside/`)); // the tree's path is a prefix: a comparison of text alone fails
  assert.equal(system.tree, SYSTEM);
  assert.ok(system.bundle.startsWith(`${SYSTEM}/`));
  assert.match(system.bundle, /two_window_check/);
  assert.equal(fs.existsSync(beside.bundle), false);
});

test('configureArgs: the tree of P27 with the option ON, nothing else changed', () => {
  assert.deepEqual(configureArgs(), ['-S', REPO_ROOT.replaceAll('\\', '/'), '-B', OFF_TREE, `-D${OPTION}=ON`]);
});

test('runProgram: killed after 90 s, behind a seeded profile that is removed', (t) => {
  const root = tempFolder(t);
  assert.equal(RUN_LIMIT_MS, 90_000);
  const start = (touchSeed) => runProgram(['--self-test'], 'planted.log', {
    root,
    run: (command, args, log, { env, guardMs }) => {
      assert.equal(command, abs(PROGRAM));
      assert.deepEqual([args, log, guardMs], [['--self-test'], 'planted.log', 90_000]);
      for (const name of ['APPDATA', 'LOCALAPPDATA', 'USERPROFILE']) {
        assert.ok(env[name].startsWith(path.resolve(root) + path.sep), `${name} ${env[name]}`);
      }
      const seed = path.join(env.APPDATA, 'Krate Audio', 'Vorago', 'update_state.json');
      assert.ok(fs.existsSync(seed));
      if (touchSeed) fs.writeFileSync(seed, '{}');
      return { exitCode: 0 };
    },
  });
  assert.deepEqual(start(false), { exitCode: 0, seedUnchanged: true });
  assert.equal(start(true).seedUnchanged, false);
  assert.deepEqual(fs.readdirSync(root), []);
});
