// Tests for lane-b25-build.mjs and lane-common.mjs (specs/krate-demo-phase25 tasks.md T021; plan §10.1).
// Run: node --test specs/krate-demo-phase25/evidence/lane-b25.test.mjs
// Nothing is built, no system folder is listed and no plugin is loaded: every case gives main() a planted repository in a
// temporary folder and seams that only write down what the lane asked for.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { CORE_OBJECT_DIRS, main, OBJECT_DIRS } from './lane-b25-build.mjs';
import { abs, phaseBase, PHASE_TREE, RECORDS_DIR, referenceBundleSha, sha256File } from './lane-common.mjs';

const TREE = 'build/krate-demo-probes';
const OUT = 'specs/krate-demo-phase25/evidence/records/lane-b25';
const HEAD = 'a'.repeat(40);
const SWITCHES = ['VSTWORK_COPY_TO_VST3_FOLDER', 'VSTWORK_INSTALL_PRESETS'];
const TESTS_EXE = `${TREE}/bin/Release/krate_demo_host_tests.exe`;
const BUNDLE = `${TREE}/VST3/Release/Profundum.vst3`;
const BUNDLE_BINARY = `${BUNDLE}/Contents/x86_64-win/Profundum.vst3`;
const BUILT = [
  `${TREE}/bin/Release/krate_demo_host.exe`,
  TESTS_EXE,
  `${TREE}/VST3/Release/KrateDemoFixture.vst3/Contents/x86_64-win/KrateDemoFixture.vst3`,
  `${TREE}/bin/Release/krate_demo_fixture_tests.exe`,
];
const PROFUNDUM_CASE = 'KrateDemoHostProfundum_Controllers';
const PACING_CASES = ['KrateDemoHost_RealtimePacingBound', 'KrateDemoHost_RealtimePacingWithControllers'];
const CHANGED = ['apps/krate-demo/host/src/midi_mapping.cpp', 'apps/krate-demo/host/tests/pacing_test.cpp'];
const COMPILED = '  midi_mapping.cpp\r\n  pacing_test.cpp\r\n';
const KEPT = `${TREE}/apps/krate-demo/host/krate_demo_host_sdk_glue.dir/Release/module.obj`;

const green = (name) => `Filters: "${name}"\nP5-01-RESULT ${JSON.stringify({ case: name, pass: true, blocks: 11250 })}\n`
  + 'All tests passed (9 assertions in 1 test case)\n';

// A planted repository: the phase tree's cache, its binaries, one object file per folder and an earlier record.
function plant(t, { on } = {}) {
  const repo = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-b25-'));
  t.after(() => fs.rmSync(repo, { recursive: true, force: true }));
  const write = (name, content) => {
    const file = path.join(repo, name);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, content);
  };
  const cache = (switchOn) => write(`${TREE}/CMakeCache.txt`,
    `${SWITCHES.map((s) => `${s}:BOOL=${s === switchOn ? 'ON' : 'OFF'}`).join('\n')}\n`);
  cache(on);
  for (const file of [...BUILT, BUNDLE_BINARY]) write(file, `planted ${file}`);
  for (const dir of [...OBJECT_DIRS, ...CORE_OBJECT_DIRS]) write(`${dir}/planted.obj`, 'object');
  write(KEPT, 'object');
  write(`${OUT}/earlier.log`, 'earlier');
  return { repo, write, cache };
}

const listTree = (dir) => fs.readdirSync(dir, { recursive: true, withFileTypes: true }).map((e) => {
  const file = path.join(e.parentPath, e.name);
  return e.isDirectory() ? file : `${file} ${fs.statSync(file).mtimeMs} ${sha256File(file)}`;
}).sort();

const ended = (exitCode, log = 'planted.log') => ({ command: 'planted', exitCode, error: null, log });
const objectsLeft = (repo) => [...OBJECT_DIRS, ...CORE_OBJECT_DIRS].filter((dir) => fs.existsSync(path.join(repo, dir)));

// main() on the planted repository; { code, lines, steps }. `cases` gives a case another { exitCode, text }.
async function lane(repo, { argv = [], cases = {}, buildLog = COMPILED, ...seams } = {}) {
  const lines = [];
  const steps = [];
  const inRepo = (p) => path.relative(repo, p).replaceAll('\\', '/');
  const code = await main(argv, {
    repo,
    say: (line) => lines.push(line),
    busy: () => null,
    tool: () => {},
    committed: () => {},
    head: () => HEAD,
    reference: () => sha256File(path.join(repo, BUNDLE_BINARY)),
    changed: () => CHANGED,
    list: (file) => steps.push(['listing', inRepo(file)]),
    compare: (a, b) => {
      steps.push(['compare', inRepo(a), inRepo(b)]);
      return { identical: true, lines: ['identical'] };
    },
    build: (tree, targets, log) => {
      steps.push(['build', inRepo(tree), targets, objectsLeft(repo)]);
      fs.writeFileSync(log, buildLog);
      return ended(0, log);
    },
    warnings: (log) => {
      steps.push(['warnings', inRepo(log)]);
      return ended(0);
    },
    run: (command, args, log, { env = {} } = {}) => {
      steps.push(['run', inRepo(command), args, inRepo(log), env.KRATE_DEMO_PROFUNDUM_VST3 ?? null]);
      const { exitCode = 0, text = green(args[0]) } = cases[args[0]] ?? {};
      fs.writeFileSync(log, text);
      return ended(exitCode, log);
    },
    settle: async (ms) => steps.push(['settle', ms]),
    ...seams,
  });
  return { code, lines, steps };
}

const readRecord = (repo) => JSON.parse(fs.readFileSync(path.join(repo, OUT, 'result.json'), 'utf8'));

// ---- the steps --------------------------------------------------------------------------------------------------------

test('the steps of plan 10.1, in order, with their exact commands', async (t) => {
  const { repo } = plant(t);
  const { code, lines, steps } = await lane(repo);
  assert.equal(code, 0, lines.join('\n'));
  assert.deepEqual(steps, [
    ['listing', `${OUT}/listing-before.json`],
    // The empty list: no object folder is left when the build starts.
    ['build', TREE, ['krate_demo_host', 'krate_demo_host_tests', 'KrateDemoFixture', 'krate_demo_fixture_tests'], []],
    ['warnings', `${OUT}/build.log`],
    ['run', TESTS_EXE, [PROFUNDUM_CASE], `${OUT}/profundum.log`, path.resolve(repo, BUNDLE)],
    ['listing', `${OUT}/listing-after.json`],
    ['compare', `${OUT}/listing-before.json`, `${OUT}/listing-after.json`],
    ['settle', 20_000],
    ['run', TESTS_EXE, [PACING_CASES[0]], `${OUT}/pacing.log`, null],
    ['run', TESTS_EXE, [PACING_CASES[1]], `${OUT}/pacing.log`, null],
  ]);
});

test('in the real repository the variable of step 4 is the bundle of the phase tree, by its full path', () => {
  assert.equal(PHASE_TREE, TREE);
  const root = fileURLToPath(new URL('../../../', import.meta.url));
  assert.equal(abs(BUNDLE), path.join(root, 'build', 'krate-demo-probes', 'VST3', 'Release', 'Profundum.vst3'));
});

test('the object folders are four full names and the two core libraries, no pattern, and nothing beside them goes', async (t) => {
  const app = `${TREE}/apps/krate-demo`;
  assert.deepEqual(OBJECT_DIRS, [
    `${app}/host/krate_demo_host.dir/Release`,
    `${app}/host/tests/krate_demo_host_tests.dir/Release`,
    `${app}/fixture-plugin/KrateDemoFixture.dir/Release`,
    `${app}/fixture-plugin/tests/krate_demo_fixture_tests.dir/Release`,
  ]);
  assert.deepEqual(CORE_OBJECT_DIRS, [
    `${app}/host/krate_demo_host_core.dir/Release`,
    `${app}/fixture-plugin/krate_demo_fixture_core.dir/Release`,
  ]);
  for (const dir of [...OBJECT_DIRS, ...CORE_OBJECT_DIRS]) assert.doesNotMatch(dir, /[*?[\]{}]|\.\./);

  const { repo } = plant(t);
  assert.equal(objectsLeft(repo).length, 6);
  await lane(repo);
  assert.deepEqual(objectsLeft(repo), []);
  assert.ok(fs.existsSync(path.join(repo, KEPT)));
});

test('a passed lane: the last line, the record and both timing runs in pacing.log', async (t) => {
  const { repo } = plant(t);
  const { code, lines } = await lane(repo);
  assert.equal(code, 0, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b25-build: PASS (\d+)\/\1 checks$/);

  const record = readRecord(repo);
  assert.deepEqual([record.schemaVersion, record.lane, record.head, record.phaseBase, record.passed],
    [1, 'b25', HEAD, phaseBase(), true]);
  assert.equal(record.lastLine, lines.at(-1));
  assert.ok(record.checks.length > 0 && record.checks.every((c) => c.pass));
  assert.deepEqual(Object.values(record.binaries).map((b) => b.path).sort(), [...BUILT, BUNDLE_BINARY].sort());
  for (const b of Object.values(record.binaries)) assert.equal(b.sha256, sha256File(path.join(repo, b.path)));
  assert.deepEqual(record.pacing.map((p) => p.result.case), PACING_CASES);

  const log = fs.readFileSync(path.join(repo, OUT, 'pacing.log'), 'utf8');
  for (const name of PACING_CASES) assert.ok(log.includes(`Filters: "${name}"`), name);
  assert.ok(!fs.existsSync(path.join(repo, OUT, 'earlier.log')), 'nothing of the earlier run stays');
});

// ---- refusals ---------------------------------------------------------------------------------------------------------

// Exit 2, nothing started, nothing changed on disk, and the reason in the last line.
async function assertRefused(repo, seams, pattern) {
  const before = listTree(repo);
  const { code, lines, steps } = await lane(repo, seams);
  assert.equal(code, 2, lines.join('\n'));
  assert.match(lines.at(-1), /^lane-b25-build: refused: /);
  assert.match(lines.at(-1), pattern);
  assert.deepEqual(steps, []);
  assert.deepEqual(listTree(repo), before);
}

const throwing = (message) => () => { throw new Error(message); };

test('uncommitted sources, a busy machine and a missing CMake: refused', async (t) => {
  const { repo } = plant(t);
  await assertRefused(repo, { committed: throwing('1 uncommitted source file(s): x.cpp') }, /uncommitted/);
  await assertRefused(repo, { busy: () => 'planted.exe runs' }, /busy: planted\.exe runs/);
  await assertRefused(repo, { tool: throwing('cmake not found') }, /cmake/);
});

test('an install switch that is ON, or no configured tree: refused', async (t) => {
  for (const on of SWITCHES) await assertRefused(plant(t, { on }).repo, {}, new RegExp(on));
  const { repo } = plant(t);
  fs.rmSync(path.join(repo, TREE, 'CMakeCache.txt'));
  await assertRefused(repo, {}, /CMakeCache\.txt missing/);
});

test('a missing bundle, and one that is not the phase\'s reference: refused', async (t) => {
  const { repo } = plant(t);
  await assertRefused(repo, { reference: () => 'b'.repeat(64) }, /Profundum\.vst3.*b{64}/);
  fs.rmSync(path.join(repo, BUNDLE_BINARY));
  await assertRefused(repo, { reference: () => 'b'.repeat(64) }, /Profundum\.vst3 is missing/);
});

test('an argument: usage, exit 2, nothing started', async (t) => {
  await assertRefused(plant(t).repo, { argv: ['--unexpected'] }, /usage: .*lane-b25-build\.mjs/);
  const script = fileURLToPath(new URL('lane-b25-build.mjs', import.meta.url));
  const run = spawnSync(process.execPath, [script, '--unexpected'], { encoding: 'utf8' });
  assert.equal(run.status, 2);
  assert.match(run.stdout, /usage: /);
});

// ---- judging ----------------------------------------------------------------------------------------------------------

// Exit 1, a record that did not pass, and exactly these checks named as failed.
async function assertFailed(repo, seams, ids) {
  const result = await lane(repo, seams);
  assert.equal(result.code, 1, result.lines.join('\n'));
  assert.ok(result.lines.at(-1).startsWith(`lane-b25-build: FAIL ${ids.join(', ')} (`), result.lines.at(-1));
  assert.equal(readRecord(repo).passed, false);
  return result;
}

test('one compiler warning is red', async (t) => {
  await assertFailed(plant(t).repo, { warnings: () => ended(1) }, ['build.warnings']);
});

test('a changed file without its compile line is red, and so is a phase without a changed file', async (t) => {
  await assertFailed(plant(t).repo, { buildLog: '  pacing_test.cpp\r\n' }, ['build.compiled']);
  await assertFailed(plant(t).repo, { changed: () => [] }, ['build.compiled']);
});

test('a changed listing is red', async (t) => {
  await assertFailed(plant(t).repo, { compare: () => ({ identical: false, lines: ['C:/x'] }) }, ['listing']);
});

test('a bundle or an install switch that changed during the run is red', async (t) => {
  const first = plant(t);
  await assertFailed(first.repo, {
    warnings: () => {
      first.write(BUNDLE_BINARY, 'replaced');
      return ended(0);
    },
  }, ['bundle']);
  const second = plant(t);
  await assertFailed(second.repo, {
    warnings: () => {
      second.cache(SWITCHES[0]);
      return ended(0);
    },
  }, ['installs']);
});

test('the Profundum case must run exactly once and pass', async (t) => {
  for (const planted of [{ exitCode: 1 }, { text: 'No test cases matched\n' }]) {
    await assertFailed(plant(t).repo, { cases: { [PROFUNDUM_CASE]: planted } }, ['profundum']);
  }
});

test('a missed pacing bar is red, for each of the two cases', async (t) => {
  for (const name of PACING_CASES) {
    const missed = green(name).replace('"pass":true', '"pass":false');
    for (const planted of [
      { exitCode: 1, text: missed },
      { text: missed }, // the figures decide too, not only the exit code
      { exitCode: 1 },
      { text: 'All tests passed (9 assertions in 1 test case)\n' }, // no figures
      { text: green('KrateDemoHost_Another') }, // another case's figures
      { text: green(name).replace(/All tests.*\n/, '') }, // the case did not run to its end
    ]) {
      await assertFailed(plant(t).repo, { cases: { [name]: planted } }, [`pacing.${name}`]);
    }
  }
});

test('a failed build: no binary of an earlier build is run or recorded, the system folders are still compared', async (t) => {
  const { repo } = plant(t);
  const { steps } = await assertFailed(repo, { build: () => ended(1) },
    ['build', 'build.warnings', 'build.compiled', 'build.binaries', 'profundum', ...PACING_CASES.map((c) => `pacing.${c}`)]);
  assert.deepEqual(steps.map((s) => s[0]), ['listing', 'listing', 'compare']);
  assert.deepEqual(readRecord(repo).binaries, {});
});

test('a missing binary is red', async (t) => {
  const { repo } = plant(t);
  fs.rmSync(path.join(repo, BUILT[3]));
  await assertFailed(repo, {}, ['build.binaries']);
});

// ---- the files the lane depends on ------------------------------------------------------------------------------------

test('the cases exist under these names, with the tags that keep them out of every gate', () => {
  const tags = (file, name) => new RegExp(`TEST_CASE\\("${name}", "([^"]+)"\\)`)
    .exec(fs.readFileSync(abs(`apps/krate-demo/host/tests/${file}`), 'utf8'))?.[1];
  assert.equal(tags('profundum_test.cpp', PROFUNDUM_CASE), '[.][krate-demo-host-profundum]');
  for (const name of PACING_CASES) assert.equal(tags('pacing_test.cpp', name), '[krate-demo][host][performance]');
});

test('lane-common: this phase\'s own records, phase base and reference bundle', () => {
  assert.equal(RECORDS_DIR, 'specs/krate-demo-phase25/evidence/records');
  const start = fs.readFileSync(new URL('records/start.md', import.meta.url), 'utf8');
  assert.match(phaseBase(), /^[0-9a-f]{40}$/);
  assert.ok(start.includes(`Phase base: ${phaseBase()}`));
  assert.match(referenceBundleSha(), /^[0-9a-f]{64}$/);
  assert.ok(start.split(/\r?\n/).find((l) => l.startsWith('| `Profundum.vst3/')).includes(referenceBundleSha()));
});
