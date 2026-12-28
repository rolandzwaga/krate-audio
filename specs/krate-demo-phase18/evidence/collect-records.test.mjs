// Tests for collect-records.mjs (specs/krate-demo-phase18 tasks.md T029; plan 3.9, 7.4; SC-014, FR-036).
// Run: node --test specs/krate-demo-phase18/evidence/collect-records.test.mjs
// Every case works on a git repository of its own in a temporary folder; collect() takes no other one. Starts git only.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { FOLDERS, main } from './collect-records.mjs';
import { git as runGit } from './lane-common.mjs';

const FROM = 'specs/krate-demo-phase16/evidence/records';
const TO = 'specs/krate-demo-phase18/evidence/records';
const TRACKED = ['lane-b16-profundum', 'lane-v16-profundum', 'lane-a16-profundum']; // Phase 16 committed these
const NEW = ['lane-b16-seraphis', 'lane-v16-seraphis', 'lane-a16-seraphis', 'lane-u16-seraphis'];
const OTHER = 'lane-u16-profundum'; // committed, changed, not on the list
const BESIDE = 'half-done notes.txt'; // untracked, beside the folders

// ---- the planted repository -------------------------------------------------------------------------------------------

function write(repo, file, content) {
  fs.mkdirSync(path.dirname(path.join(repo, file)), { recursive: true });
  fs.writeFileSync(path.join(repo, file), content);
}

function git(repo, ...args) {
  const { status, stdout } = runGit(['-C', repo, ...args]);
  assert.equal(status, 0, `git ${args.join(' ')}`);
  return stdout;
}

/** The files below `folder` with their SHA-256: { 'a/b.txt': hash }; empty without the folder. */
function hashes(repo, folder) {
  const dir = path.join(repo, folder);
  if (!fs.existsSync(dir)) return {};
  return Object.fromEntries(fs.readdirSync(dir, { recursive: true, withFileTypes: true }).filter((entry) => entry.isFile())
    .map((entry) => path.join(entry.parentPath, entry.name))
    .map((file) => [path.relative(dir, file).replaceAll('\\', '/'), createHash('sha256').update(fs.readFileSync(file)).digest('hex')])
    .sort(([a], [b]) => (a < b ? -1 : 1)));
}

const statusOf = (repo) => git(repo, 'status', '--porcelain', '--untracked-files=all', '--', FROM).split('\n').filter((line) => line !== '');

/**
 * The state after lane U18: the lanes changed, deleted and added files in two of the three committed folders and wrote the
 * four new ones. With `others`, a folder that is not on the list is changed too and an untracked file lies beside them.
 * `committed` and `fresh` are the hashes of Phase 16's records before and after the lanes, by folder.
 */
function plantRepo(t, { others = false } = {}) {
  const repo = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p18-collect-'));
  t.after(() => fs.rmSync(repo, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  git(repo, 'init', '--quiet');
  git(repo, 'config', 'core.autocrlf', 'true'); // as in the real checkout
  git(repo, 'config', 'core.safecrlf', 'false');
  write(repo, '.gitignore', '/specs/krate-demo*/evidence/records/lane-*/listing-*.json\n');
  write(repo, `${FROM}/start.md`, '# Start\r\n');
  for (const folder of [...TRACKED, OTHER]) {
    write(repo, `${FROM}/${folder}/result.json`, `{"old":"${folder}"}\r\n`);
    write(repo, `${FROM}/${folder}/logs/01.log`, 'old log\r\n');
  }
  git(repo, 'add', '--all');
  git(repo, '-c', 'user.name=test', '-c', 'user.email=test@example.invalid', '-c', 'commit.gpgsign=false',
    '-c', 'core.hooksPath=no-hooks', 'commit', '--quiet', '-m', 'the records of Phase 16');
  const all = () => Object.fromEntries([...FOLDERS, OTHER].map((folder) => [folder, hashes(repo, `${FROM}/${folder}`)]));
  const committed = all();

  for (const folder of ['lane-b16-profundum', 'lane-a16-profundum', ...NEW]) {
    write(repo, `${FROM}/${folder}/result.json`, `{"new":"${folder}"}\n`);
    write(repo, `${FROM}/${folder}/frames/zoom 1/päir[1].png`, Buffer.from(`PNG ${folder}\0\r\n\n`));
    write(repo, `${FROM}/${folder}/listing-before.json`, `{"ignored":"${folder}"}\n`);
  }
  fs.rmSync(path.join(repo, FROM, 'lane-a16-profundum/logs/01.log'));
  if (others) {
    write(repo, `${FROM}/${OTHER}/result.json`, '{"new":"not on the list"}\n');
    write(repo, `${FROM}/${BESIDE}`, 'not on the list\n');
  }
  return { repo, committed, fresh: all() };
}

/** The script on a planted repository, never on the real one. -> { code, output, last } */
function collect(repo, { argv = [], ...seams } = {}) {
  assert.ok(path.resolve(repo).startsWith(path.resolve(os.tmpdir()) + path.sep), repo);
  const lines = [];
  const code = main(argv, { repo, say: (line) => lines.push(line), ...seams });
  return { code, output: lines.join('\n'), last: lines.at(-1) };
}

const copies = (repo) => Object.fromEntries(FOLDERS.map((folder) => [folder, hashes(repo, `${TO}/${folder}`)]));
const originals = (repo) => Object.fromEntries([...FOLDERS, OTHER].map((folder) => [folder, hashes(repo, `${FROM}/${folder}`)]));
const listed = (records) => Object.fromEntries(FOLDERS.map((folder) => [folder, records[folder]]));

// ---- the cases --------------------------------------------------------------------------------------------------------

test('the seven folders', () => {
  assert.deepEqual([...FOLDERS].sort(), [...TRACKED, ...NEW].sort());
  assert.ok(Object.isFrozen(FOLDERS));
});

test('copies all seven with their hashes and restores the folders', (t) => {
  const { repo, committed, fresh } = plantRepo(t);
  assert.deepEqual(Object.keys(fresh['lane-b16-seraphis']), ['frames/zoom 1/päir[1].png', 'listing-before.json', 'result.json']);
  const { code, output, last } = collect(repo);
  assert.equal(code, 0, output);
  assert.match(last, /^collect-records: PASS 7 folders, 21 files/);
  assert.deepEqual(copies(repo), listed(fresh));
  assert.deepEqual(originals(repo), committed);
  assert.deepEqual(statusOf(repo), []);
  for (const folder of FOLDERS) {
    for (const [file, sha256] of Object.entries(fresh[folder])) assert.ok(output.includes(`${sha256}  ${folder}/${file}`), `${folder}/${file}`);
  }
});

test('a folder with only untracked files is removed, and so is an empty folder inside a committed one', (t) => {
  const { repo } = plantRepo(t);
  assert.equal(collect(repo).code, 0);
  for (const folder of NEW) assert.equal(fs.existsSync(path.join(repo, FROM, folder)), false, folder);
  assert.deepEqual(fs.readdirSync(path.join(repo, FROM, 'lane-a16-profundum')).sort(), ['logs', 'result.json']);
});

test('what is not on the list stays as it is, and the last check names it', (t) => {
  const { repo, committed, fresh } = plantRepo(t, { others: true });
  const { code, last } = collect(repo);
  assert.deepEqual(copies(repo), listed(fresh));
  assert.deepEqual(originals(repo), { ...committed, [OTHER]: fresh[OTHER] });
  assert.equal(fs.readFileSync(path.join(repo, FROM, BESIDE), 'utf8'), 'not on the list\n');
  assert.equal(fs.existsSync(path.join(repo, TO, OTHER)), false);
  assert.deepEqual(statusOf(repo), [` M ${FROM}/${OTHER}/result.json`, `?? "${FROM}/${BESIDE}"`]);
  assert.equal(code, 1); // plan 3.9 step 3: git must show no change in Phase 16's records at all
  assert.match(last, /^collect-records: FAIL /);
  assert.ok(last.includes(`${OTHER}/result.json`) && last.includes(BESIDE), last);
});

// The damage is in the last folder: none of the six good ones may be restored before it.
const DAMAGE = {
  'a damaged copy': (from, to) => fs.writeFileSync(to, `${fs.readFileSync(from, 'utf8')} `),
  'a copy that was not written': () => {},
  'a copy that fails': () => { throw new Error('disk full'); },
};
for (const [name, damage] of Object.entries(DAMAGE)) {
  test(`${name}: exit 1 and nothing restored`, (t) => {
    const { repo, fresh } = plantRepo(t);
    const before = statusOf(repo);
    const copyFile = (from, to) => (from.replaceAll('\\', '/').endsWith(`${FOLDERS.at(-1)}/result.json`) ? damage(from, to) : fs.copyFileSync(from, to));
    const { code, last } = collect(repo, { copyFile });
    assert.equal(code, 1);
    assert.match(last, /^collect-records: FAIL .*nothing was restored/);
    assert.ok(last.includes(`${FOLDERS.at(-1)}/result.json`), last);
    assert.deepEqual(originals(repo), fresh);
    assert.deepEqual(statusOf(repo).filter((line) => !line.includes(TO)), before);
  });
}

const LANE_NAMES = {
  'lane-b16-profundum': 'B18', 'lane-b16-seraphis': 'B18', 'lane-v16-profundum': 'V16', 'lane-v16-seraphis': 'V18',
  'lane-a16-profundum': 'P18', 'lane-a16-seraphis': 'A18', 'lane-u16-seraphis': 'U18',
};
test('a missing or empty folder: exit 2 with its lane\'s name, nothing copied or restored', (t) => {
  const { repo } = plantRepo(t);
  for (const folder of FOLDERS) {
    const [dir, aside] = [path.join(repo, FROM, folder), path.join(repo, 'aside')];
    fs.renameSync(dir, aside);
    for (const empty of [false, true]) {
      if (empty) fs.mkdirSync(dir);
      const before = originals(repo);
      const { code, last } = collect(repo);
      assert.equal(code, 2, folder);
      assert.ok(last.includes(`lane ${LANE_NAMES[folder]} `) && last.includes(`${folder} `), last);
      assert.equal(fs.existsSync(path.join(repo, TO)), false);
      assert.deepEqual(originals(repo), before);
    }
    fs.rmdirSync(dir);
    fs.renameSync(aside, dir);
  }
});

// A run that stopped while restoring leaves committed files in Phase 16's folder and the only new ones in the copy.
test('an earlier copy with other content is not overwritten: exit 2, nothing changed', (t) => {
  const { repo, fresh } = plantRepo(t);
  for (const file of ['result.json', 'only in the copy.txt']) {
    const copy = `${TO}/lane-b16-profundum/${file}`;
    write(repo, copy, 'the only new record\n');
    const { code, last } = collect(repo);
    assert.equal(code, 2);
    assert.ok(last.includes(copy), last);
    assert.deepEqual(hashes(repo, TO), { [`lane-b16-profundum/${file}`]: createHash('sha256').update('the only new record\n').digest('hex') });
    assert.deepEqual(originals(repo), fresh);
    fs.rmSync(path.join(repo, copy));
  }
  // The same content is no conflict: an interrupted copy can be repeated.
  write(repo, `${TO}/lane-b16-profundum/result.json`, fs.readFileSync(path.join(repo, FROM, 'lane-b16-profundum/result.json')));
  assert.equal(collect(repo).code, 0);
});

test('a file written after the copies were made is not deleted', (t) => {
  const { repo } = plantRepo(t);
  const late = `${FROM}/lane-b16-seraphis/late.log`;
  let left = 21;
  const copyFile = (from, to) => {
    fs.copyFileSync(from, to);
    left -= 1;
    if (left === 0) write(repo, late, 'late\n');
  };
  const { code, last } = collect(repo, { copyFile });
  assert.equal(code, 1);
  assert.ok(last.includes('late.log'), last);
  assert.equal(fs.readFileSync(path.join(repo, late), 'utf8'), 'late\n');
});

test('an argument is a usage error', (t) => {
  const { repo, fresh } = plantRepo(t);
  const { code, last } = collect(repo, { argv: ['--force'] });
  assert.equal(code, 2);
  assert.match(last, /^usage: /);
  assert.deepEqual(originals(repo), fresh);
});
