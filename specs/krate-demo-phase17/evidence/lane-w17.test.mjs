// Tests for lane-w17.mjs (specs/krate-demo-phase17 tasks.md T048): the rules of SC-030 and the window half of SC-033.
// Run: node --test specs/krate-demo-phase17/evidence/lane-w17.test.mjs
//
// Every case works on a git repository of its own below the phase's scratch root, with four planted record folders. No
// case calls --fixture, and lane() refuses a repository outside the scratch root, so the real record folders are never
// touched.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { SCRATCH_DIR } from './lane-common.mjs';
import { fixtureCommand, gitEnv, LANES, main, staleBinaries } from './lane-w17.mjs';

const P11 = 'specs/krate-demo-phase11/evidence/records';
const P13 = 'specs/krate-demo-phase13/evidence/records';
const B11 = `${P11}/lane-b11`;
const W11 = `${P11}/lane-w11`;
const B13 = `${P13}/lane-b13`;
const W13 = `${P13}/lane-w13`;
const FOLDERS = [B11, W11, B13, W13];
const OUT = 'specs/krate-demo-phase17/evidence/records/lane-w17';
const BASE = '0123456789abcdef0123456789abcdef01234567';
const OTHER = 'f'.repeat(40);
const PASS = 'lane-w17: PASS 28 of 28 and 38 of 38 frames judged yes, records of Phases 11 and 13 unchanged';

// ---- the planted repository -------------------------------------------------------------------------------------------

const read = (repo, file) => fs.readFileSync(path.join(repo, file), 'utf8');
const exists = (repo, file) => fs.existsSync(path.join(repo, file));
const readRecord = (repo, file) => JSON.parse(read(repo, file));

function write(repo, file, content) {
  fs.mkdirSync(path.dirname(path.join(repo, file)), { recursive: true });
  fs.writeFileSync(path.join(repo, file), content);
}

const writeRecord = (repo, file, value) => write(repo, file, `${JSON.stringify(value, null, 2)}\n`);

function git(repo, ...args) {
  const r = spawnSync('git', args, { cwd: repo, env: gitEnv(), encoding: 'utf8', windowsHide: true });
  assert.equal(r.status, 0, `git ${args.join(' ')}: ${r.stderr}`);
  return r.stdout.trim();
}

function commitAll(repo, message) {
  git(repo, 'add', '--all');
  git(repo, '-c', 'user.name=test', '-c', 'user.email=test@example.invalid', '-c', 'commit.gpgsign=false',
    '-c', 'core.hooksPath=no-hooks', 'commit', '--quiet', '-m', message);
}

const pngNames = (perZoom) => [100, 150].flatMap((zoom) => Array.from({ length: perZoom }, (_, i) => `zoom-${zoom}/frame-${i + 1}.png`));

/** A window lane's record: `perZoom` frames at each zoom step and one answered line per frame. */
function plantWindowRecord(repo, folder, perZoom, head, stamp) {
  writeRecord(repo, `${folder}/result.json`, { head, passed: true, lastLine: `${stamp} PASS` });
  const rows = pngNames(perZoom).map((name) => {
    const bytes = Buffer.from(`PNG ${stamp} ${folder} ${name}\0\r\n\n`);
    write(repo, `${folder}/${name}`, bytes);
    return `| \`${name}\` | the page | ${crypto.createHash('sha256').update(bytes).digest('hex')} | yes | a note |`;
  });
  write(repo, `${folder}/judgement.md`, ['# Judgement', '', '| Frame | Must show | SHA-256 | Answer | Note |', '|---|---|---|---|---|', ...rows, ''].join('\n'));
}

function plantBuildRecord(repo, folder, head, stamp) {
  writeRecord(repo, `${folder}/result.json`, { head, passed: true, lastLine: `${stamp} PASS` });
  write(repo, `${folder}/build.log`, `built ${stamp}\n`);
  write(repo, `${folder}/listing-before.json`, `{"roots":"real paths ${stamp}"}\n`);
}

/** What the four lanes write: each deletes its folder and writes it again. */
function plantRecords(repo, head, stamp) {
  for (const folder of FOLDERS) fs.rmSync(path.join(repo, folder), { recursive: true, force: true });
  plantBuildRecord(repo, B11, head, stamp);
  plantWindowRecord(repo, W11, 14, head, stamp);
  plantBuildRecord(repo, B13, head, stamp);
  plantWindowRecord(repo, W13, 19, head, stamp);
}

/** A repository with the old records committed, and the line endings and ignore rule of the real one. */
function plantRepo(t) {
  fs.mkdirSync(SCRATCH_DIR, { recursive: true });
  const repo = fs.mkdtempSync(path.join(SCRATCH_DIR, 'lane-w17-test-'));
  t.after(() => fs.rmSync(repo, { recursive: true, force: true }));
  git(repo, 'init', '--quiet');
  git(repo, 'config', 'core.autocrlf', 'true');
  git(repo, 'config', 'core.safecrlf', 'false');
  write(repo, '.gitignore', '/specs/krate-demo*/evidence/records/lane-*/listing-*.json\n');
  write(repo, 'specs/krate-demo-phase17/evidence/records/start.md', `# Start\n\n## Phase base: ${BASE}\n`);
  write(repo, `${P11}/suites.txt`, 'a record beside the four folders\n');
  plantRecords(repo, OTHER, 'old');
  commitAll(repo, 'the old records');
  return repo;
}

/** plantRepo after a good run of steps 2 to 4 and of --fixture; `repo` and its HEAD. */
function plantRun(t) {
  const repo = plantRepo(t);
  const head = git(repo, 'rev-parse', 'HEAD');
  plantRecords(repo, head, 'new');
  writeRecord(repo, `${OUT}/fixture-window.json`, { head, exitCode: 0, passed: true });
  write(repo, `${OUT}/fixture-window.log`, 'Tests  1 passed (1)\n');
  return { repo, head };
}

/** The lane on a planted repository, never on the real one. -> { code, output, last } */
async function lane(repo, arg) {
  assert.ok(path.resolve(repo).startsWith(path.resolve(SCRATCH_DIR) + path.sep), repo);
  assert.notEqual(arg, '--fixture');
  const lines = [];
  const code = await main([arg], { repo, say: (line) => lines.push(line) });
  return { code, output: lines.join('\n'), last: lines.at(-1) };
}

const statusOf = (repo, ...paths) => git(repo, 'status', '--porcelain=v1', '--untracked-files=all', '--', ...paths);

function editJudgement(repo, folder, edit) {
  const file = `${folder}/judgement.md`;
  const before = read(repo, file);
  const after = edit(before);
  assert.notEqual(after, before, 'the edit changed nothing');
  write(repo, file, after);
}

// ---- the command line -------------------------------------------------------------------------------------------------

test('the four folders and the number of their frames', () => {
  assert.deepEqual(LANES.map(({ folder, frames }) => [folder, frames]), [[B11, null], [W11, 28], [B13, null], [W13, 38]]);
});

test('no argument, two arguments and an unknown one are usage errors and write nothing', async (t) => {
  const { repo } = plantRun(t);
  const before = statusOf(repo);
  for (const argv of [[], ['--check', '--judge'], ['--all']]) {
    assert.equal(await main(argv, { repo, say: () => {} }), 2, argv.join(' '));
  }
  assert.equal(statusOf(repo), before);
});

test('the fixture\'s window case: the npm script, the file, and the three variables', () => {
  const { args, env } = fixtureCommand({ PATH: 'p' });
  assert.deepEqual(args.slice(1), ['--prefix', 'apps/krate-demo', 'run', 'test:host', '--', 'tests/host-real/presentation-fixture.test.ts']);
  assert.match(args[0], /npm-cli\.js$/);
  assert.equal(env.PATH, 'p');
  assert.equal(env.KRATE_DEMO_PRESENTATION_EDITOR, '1');
  assert.match(env.KRATE_DEMO_HOST_EXE.replaceAll('\\', '/'), /\/build\/krate-demo-probes\/bin\/Release\/krate_demo_host\.exe$/);
  assert.match(env.KRATE_DEMO_FIXTURE_VST3.replaceAll('\\', '/'), /\/build\/krate-demo-probes\/VST3\/Release\/KrateDemoFixture\.vst3$/);
});

test('the fixture\'s window case runs only on the two binaries that lane B17 recorded', () => {
  const built = { krateDemoHost: { sha256: 'a' }, krateDemoFixture: { sha256: 'b' }, profundum: { sha256: 'c' } };
  assert.deepEqual(staleBinaries(built, { krateDemoHost: { sha256: 'a' }, krateDemoFixture: { sha256: 'b' } }), []);
  assert.match(staleBinaries(built, { krateDemoHost: { sha256: 'x' }, krateDemoFixture: { sha256: 'b' } }).join(), /krate_demo_host\.exe$/);
  assert.match(staleBinaries(built, { krateDemoHost: { sha256: 'a' } }).join(), /KrateDemoFixture\.vst3$/);
  assert.equal(staleBinaries(undefined, {}).length, 2);
});

// ---- --check ----------------------------------------------------------------------------------------------------------

test('--check: committed records pass; an ignored listing and a change elsewhere do not matter', async (t) => {
  const repo = plantRepo(t);
  write(repo, `${B11}/listing-after.json`, '{}\n');
  write(repo, `${P11}/suites.txt`, 'changed\n');
  assert.equal((await lane(repo, '--check')).code, 0);
});

test('--check: a changed, a deleted, a new and a staged file in any of the four folders is exit 2, and stays', async (t) => {
  const repo = plantRepo(t);
  const changes = [
    [B11, () => write(repo, `${B11}/build.log`, 'changed\n')],
    [W11, () => fs.rmSync(path.join(repo, W11, 'zoom-100/frame-1.png'))],
    [B13, () => write(repo, `${B13}/new.log`, 'new\n')],
    [W13, () => { write(repo, `${W13}/judgement.md`, 'changed\n'); git(repo, 'add', '--', W13); }],
  ];
  for (const [folder, change] of changes) {
    change();
    const before = statusOf(repo);
    const { code, last } = await lane(repo, '--check');
    assert.equal(code, 2, folder);
    assert.match(last, new RegExp(`refused.*${folder}`));
    assert.equal(statusOf(repo), before);
    git(repo, 'reset', '--hard', '--quiet');
    git(repo, 'clean', '-fd', '--quiet');
  }
  assert.equal((await lane(repo, '--check')).code, 0);
});

test('--check: a folder with no committed record is exit 2, since nothing could be restored', async (t) => {
  const repo = plantRepo(t);
  git(repo, 'rm', '-r', '--quiet', '--', B13);
  commitAll(repo, 'no record');
  const { code, last } = await lane(repo, '--check');
  assert.equal(code, 2);
  assert.match(last, new RegExp(B13));
});

// ---- --judge ----------------------------------------------------------------------------------------------------------

test('--judge: a good run passes, is copied without the listings, and the old records are back', async (t) => {
  const { repo, head } = plantRun(t);
  const wanted = Object.fromEntries(FOLDERS.map((folder) => [folder,
    fs.readdirSync(path.join(repo, folder), { recursive: true, withFileTypes: true }).filter((e) => e.isFile())
      .map((e) => path.relative(path.join(repo, folder), path.join(e.parentPath, e.name)).replaceAll('\\', '/'))
      .filter((name) => !name.startsWith('listing-')).sort()
      .map((name) => [name, fs.readFileSync(path.join(repo, folder, name)).toString('base64')])]));
  write(repo, `${W13}/zoom-100/extra.json`, '{}\n');
  wanted[W13].push(['zoom-100/extra.json', Buffer.from('{}\n').toString('base64')]);

  const { code, last } = await lane(repo, '--judge');
  assert.equal(last, PASS);
  assert.equal(code, 0);

  for (const folder of FOLDERS) {
    const copy = path.join(repo, OUT, path.basename(folder));
    const copied = fs.readdirSync(copy, { recursive: true, withFileTypes: true }).filter((e) => e.isFile())
      .map((e) => path.relative(copy, path.join(e.parentPath, e.name)).replaceAll('\\', '/')).sort()
      .map((name) => [name, fs.readFileSync(path.join(copy, name)).toString('base64')]);
    assert.deepEqual(copied, wanted[folder].sort(([a], [b]) => (a < b ? -1 : 1)), folder);
  }
  assert.equal(statusOf(repo, ...FOLDERS), '');
  assert.equal(readRecord(repo, `${W11}/result.json`).lastLine, 'old PASS');
  assert.ok(!exists(repo, `${W13}/zoom-100/extra.json`));

  const result = readRecord(repo, `${OUT}/result.json`);
  assert.equal(result.head, head);
  assert.equal(result.phaseBase, BASE);
  assert.equal(result.passed, true);
  assert.equal(result.lastLine, PASS);
  assert.deepEqual(result.failures, []);
  assert.deepEqual(result.fixtureWindow, { head, exitCode: 0, passed: true });
  assert.ok(exists(repo, `${OUT}/fixture-window.log`));
});

// Each: what is wrong, how it is planted, what the last line must say.
const setRecord = (folder, change) => (repo) => {
  writeRecord(repo, `${folder}/result.json`, { ...readRecord(repo, `${folder}/result.json`), ...change });
};
const setFixture = (change) => (repo, head) => writeRecord(repo, `${OUT}/fixture-window.json`, { head, exitCode: 0, passed: true, ...change });
const dropLine = (text) => text.replace(/^\| `zoom-150\/frame-3\.png`.*\n/m, '');
const RED = [
  ...FOLDERS.map((folder) => [`${folder} did not pass`, setRecord(folder, { passed: false }), /did not pass/]),
  ...FOLDERS.map((folder) => [`${folder} names another HEAD`, setRecord(folder, { head: OTHER }), new RegExp(OTHER)]),
  ['a record is missing', (repo) => fs.rmSync(path.join(repo, B13, 'result.json')), /lane-b13: .*result\.json/],
  ['a record is no JSON', (repo) => write(repo, `${B11}/result.json`, '{'), /lane-b11: /],
  ['a judgement is missing', (repo) => fs.rmSync(path.join(repo, W11, 'judgement.md')), /lane-w11: .*judgement\.md/],
  ['27 answers', (repo) => editJudgement(repo, W11, dropLine), /lane-w11: 27 lines .* 28/],
  ['37 answers', (repo) => editJudgement(repo, W13, dropLine), /lane-w13: 37 lines .* 38/],
  ['a line twice instead of another', (repo) => editJudgement(repo, W11, (text) => {
    const line = /^\| `zoom-150\/frame-4\.png`.*\n/m.exec(text)[0];
    return `${dropLine(text)}${line}`;
  }), /frame-4\.png: 2 lines.*frame-3\.png: no line/],
  ['a "no"', (repo) => editJudgement(repo, W13, (text) => text.replace('| yes |', '| no |')), /frame-1\.png: the answer is "no"/],
  ['an unanswered line', (repo) => editJudgement(repo, W11, (text) => text.replace('| yes |', '| yes / no |')), /the answer is "yes \/ no"/],
  ['a hash that is not the PNG\'s', (repo) => write(repo, `${W11}/zoom-100/frame-2.png`, 'another picture'), /lane-w11: zoom-100\/frame-2\.png: .*SHA-256/],
  ['a PNG that is gone', (repo) => fs.rmSync(path.join(repo, W13, 'zoom-150/frame-19.png')), /zoom-150\/frame-19\.png: .*missing/],
  ['no fixture record', (repo) => fs.rmSync(path.join(repo, OUT, 'fixture-window.json')), /fixture window: /],
  ['a red fixture record', setFixture({ exitCode: 1, passed: false }), /fixture window: exit 1/],
  ['a fixture run that was killed', setFixture({ exitCode: null, passed: false }), /fixture window: exit null/],
  ['a fixture record of another HEAD', setFixture({ head: OTHER }), new RegExp(`fixture window: .*${OTHER}`)],
];

for (const [what, plant, reason] of RED) {
  test(`--judge: red, copied and restored: ${what}`, async (t) => {
    const { repo, head } = plantRun(t);
    plant(repo, head);
    const { code, last } = await lane(repo, '--judge');
    assert.equal(code, 1);
    assert.match(last, /^lane-w17: FAIL /);
    assert.match(last, reason);
    const result = readRecord(repo, `${OUT}/result.json`);
    assert.equal(result.passed, false);
    assert.equal(result.lastLine, last);
    assert.equal(read(repo, `${OUT}/lane-b11/build.log`), 'built new\n');
    assert.equal(statusOf(repo, ...FOLDERS), '');
  });
}

test('--judge: a copy that differs from the original is red, and the new records stay where they are', async (t) => {
  const { repo } = plantRun(t);
  const before = statusOf(repo, ...FOLDERS);
  const lines = [];
  const damage = (from, to) => { fs.copyFileSync(from, to); if (to.endsWith('build.log')) fs.appendFileSync(to, 'x'); };
  assert.equal(await main(['--judge'], { repo, say: (line) => lines.push(line), copyFile: damage }), 1);
  assert.match(lines.at(-1), /lane-b11: .*build\.log.*not restored/);
  assert.equal(statusOf(repo, ...FOLDERS), before);
  assert.equal(read(repo, `${B11}/build.log`), 'built new\n');
  assert.equal(readRecord(repo, `${OUT}/result.json`).passed, false);
});

test('--judge: files of an earlier copy do not stay', async (t) => {
  const { repo } = plantRun(t);
  write(repo, `${OUT}/lane-w11/zoom-100/left-over.png`, 'old');
  assert.equal((await lane(repo, '--judge')).last, PASS);
  assert.ok(!exists(repo, `${OUT}/lane-w11/zoom-100/left-over.png`));
});

test('--judge: a second call finds no new record, is exit 2 and leaves the first verdict and its copies', async (t) => {
  const { repo } = plantRun(t);
  assert.equal((await lane(repo, '--judge')).code, 0);
  const { code, last } = await lane(repo, '--judge');
  assert.equal(code, 2);
  assert.match(last, /refused/);
  assert.equal(readRecord(repo, `${OUT}/result.json`).lastLine, PASS);
  assert.equal(readRecord(repo, `${OUT}/lane-w11/result.json`).lastLine, 'new PASS');
});

// ---- --restore --------------------------------------------------------------------------------------------------------

test('--restore: a changed, a deleted and a new file are undone, and nothing outside the four folders is touched', async (t) => {
  const repo = plantRepo(t);
  write(repo, `${B11}/build.log`, 'changed\n');
  fs.rmSync(path.join(repo, W11), { recursive: true });
  write(repo, `${W13}/zoom-100/new file.png`, 'new');
  write(repo, `${B13}/listing-after.json`, 'ignored by git\n');
  write(repo, `${P11}/suites.txt`, 'changed outside\n');
  write(repo, `${P11}/lane-b110/new.txt`, 'new outside\n');
  write(repo, `${OUT}/fixture-window.json`, '{}\n');
  const outside = [`${P11}/suites.txt`, `${P11}/lane-b110`, OUT];
  const before = statusOf(repo, ...outside);

  const { code, last } = await lane(repo, '--restore');
  assert.equal(code, 0, last);
  assert.equal(statusOf(repo, ...FOLDERS), '');
  assert.equal(read(repo, `${B11}/build.log`).trim(), 'built old');
  assert.ok(exists(repo, `${W11}/zoom-150/frame-14.png`));
  assert.ok(!exists(repo, `${W13}/zoom-100/new file.png`));
  assert.equal(statusOf(repo, ...outside), before);
  assert.equal(read(repo, `${P11}/suites.txt`), 'changed outside\n');
  assert.ok(exists(repo, `${B13}/listing-after.json`), 'git cannot bring back a file it ignores, so none is deleted');
});

test('--restore: what git still shows as changed is exit 1', async (t) => {
  const repo = plantRepo(t);
  write(repo, `${B11}/build.log`, 'changed\n');
  git(repo, 'add', '--', B11);
  const { code, last } = await lane(repo, '--restore');
  assert.equal(code, 1);
  assert.match(last, /build\.log/);
});
