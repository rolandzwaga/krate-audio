// Tests for test-profile.mjs (specs/krate-demo-phase11 tasks.md T002; plan §6 item 2, PD18).
// Run: node --test specs/krate-demo-phase11/evidence/test-profile.test.mjs
// Every profile root is an fs.mkdtemp directory; the children are Node scripts, never a plugin or a test executable.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath, pathToFileURL } from 'node:url';

import { makeProfile, removeProfile, runWithProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = fileURLToPath(new URL('./test-profile.mjs', import.meta.url));
const REDIRECTED = ['APPDATA', 'LOCALAPPDATA', 'USERPROFILE'];
const SEED_RELATIVE = path.join('Krate Audio', 'Profundum', 'update_state.json');

// { dir, root }: a scratch directory for child scripts and reports, and the (not yet existing) profile root in it.
function scratch(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-test-profile-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return { dir, root: path.join(dir, 'root') };
}

// The wrapper's command line in a process of its own, with its profiles under `root` instead of F:/tmp.
function wrapper({ dir, root }, command) {
  const driver = path.join(dir, 'driver.mjs');
  fs.writeFileSync(driver, `import { main } from ${JSON.stringify(pathToFileURL(SCRIPT).href)};
process.exitCode = main(process.argv.slice(2), { root: ${JSON.stringify(root)} });
`);
  return spawnSync(process.execPath, [driver, ...command], { encoding: 'utf8' });
}

function childScript({ dir }, source) {
  const file = path.join(dir, 'child.cjs');
  fs.writeFileSync(file, `const fs = require('fs'); const path = require('path');\n${source}\n`);
  return file;
}

const isBelow = (dir, p) => {
  const rel = path.relative(dir, p);
  return rel !== '' && !rel.startsWith('..') && !path.isAbsolute(rel);
};
const assertNoProfileLeft = ({ root }) => assert.deepEqual(fs.readdirSync(root), []);

test('the child sees the three redirected variables and a seed written before it started', (t) => {
  const s = scratch(t);
  const report = path.join(s.dir, 'report.json');
  const child = childScript(s, `
    const seed = path.join(process.env.APPDATA, ${JSON.stringify(SEED_RELATIVE)});
    fs.writeFileSync(process.argv[2], JSON.stringify({
      env: process.env, seed: fs.readFileSync(seed, 'utf8'),
      exist: ${JSON.stringify(REDIRECTED)}.map((name) => fs.statSync(process.env[name]).isDirectory()),
    }));`);
  const before = Date.now() / 1000;
  const run = wrapper(s, [process.execPath, child, report]);
  assert.equal(run.status, 0, run.stderr);

  const seen = JSON.parse(fs.readFileSync(report, 'utf8'));
  const profileName = path.relative(s.root, seen.env.APPDATA).split(path.sep)[0];
  const profileDir = path.join(s.root, profileName);
  for (const name of REDIRECTED) assert.ok(isBelow(profileDir, seen.env[name]), `${name} = ${seen.env[name]}`);
  assert.deepEqual(seen.exist, [true, true, true]);
  const epoch = JSON.parse(seen.seed).last_check_epoch;
  assert.ok(Number.isInteger(epoch) && Math.abs(epoch - before) <= 5, `last_check_epoch ${epoch}, now ${before}`);
  assertNoProfileLeft(s);
});

test('a base environment with other spellings yields exactly one key each and is not changed', (t) => {
  const s = scratch(t);
  const baseEnv = {
    AppData: 'X:\\a', APPDATA: 'X:\\b', LocalAppData: 'X:\\c', userprofile: 'X:\\d', Path: 'X:\\p', ProgramData: 'X:\\pd',
  };
  const copy = { ...baseEnv };
  const profile = makeProfile({ root: s.root, baseEnv, now: () => 1700000000999 });
  assert.deepEqual(baseEnv, copy);
  for (const name of REDIRECTED) {
    assert.deepEqual(Object.keys(profile.env).filter((k) => k.toUpperCase() === name), [name]);
    assert.ok(isBelow(profile.dir, profile.env[name]));
  }
  assert.equal(profile.env.Path, 'X:\\p');
  assert.equal(profile.env.ProgramData, 'X:\\pd');
  assert.equal(profile.seedPath, path.join(profile.env.APPDATA, SEED_RELATIVE));
  assert.deepEqual(profile.seedBytes, Buffer.from('{"last_check_epoch":1700000000}'));
  assert.deepEqual(fs.readFileSync(profile.seedPath), profile.seedBytes);
});

for (const code of [0, 1, 7]) {
  test(`output and exit code ${code} pass through, and the wrapper prints nothing of its own`, (t) => {
    const s = scratch(t);
    const child = childScript(s, `
      process.stdout.write('out ' + JSON.stringify(process.argv.slice(3)) + '\\n');
      process.stderr.write('err\\n');
      process.exitCode = Number(process.argv[2]);`);
    const args = ['a b', '[presentation]~[long]', '--flag', 'quote"d'];
    const run = wrapper(s, [process.execPath, child, String(code), ...args]);
    assert.equal(run.status, code);
    assert.equal(run.stdout, `out ${JSON.stringify(args)}\n`);
    assert.equal(run.stderr, 'err\n');
    assertNoProfileLeft(s);
  });
}

const SEED_DAMAGE = {
  rewrites: "fs.writeFileSync(seed, '{\"last_check_epoch\":1}');",
  deletes: 'fs.rmSync(seed);',
};
for (const [verb, damage] of Object.entries(SEED_DAMAGE)) {
  for (const code of [0, 7]) {
    test(`a child that ${verb} the seed and exits ${code}: GATE RED settings as the last line, exit 1`, (t) => {
      const s = scratch(t);
      const child = childScript(s, `
        const seed = path.join(process.env.APPDATA, ${JSON.stringify(SEED_RELATIVE)});
        ${damage}
        console.log('GATE GREEN');
        process.exitCode = ${code};`);
      const run = wrapper(s, [process.execPath, child]);
      assert.equal(run.status, 1);
      const lines = run.stdout.trimEnd().split(/\r?\n/);
      assert.equal(lines.length, 2);
      assert.equal(lines[0], 'GATE GREEN');
      assert.match(lines[1], /^GATE RED settings:/);
      assertNoProfileLeft(s);
    });
  }
}

test('runWithProfile reports the exit code and the seed comparison to a lane', (t) => {
  const s = scratch(t);
  const child = childScript(s, 'process.exitCode = 7;');
  const run = runWithProfile(process.execPath, [child], { root: s.root });
  assert.equal(run.status, 7);
  assert.equal(run.seedUnchanged, true);
  assertNoProfileLeft(s);
});

test('a command that cannot start: a reason on stderr, exit 2, no profile left', (t) => {
  const s = scratch(t);
  const run = wrapper(s, [path.join(s.dir, 'no-such-program.exe')]);
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /cannot start .*no-such-program\.exe/);
  assertNoProfileLeft(s);
});

test('makeProfile twice gives two directories, and removeProfile removes only its own', (t) => {
  const s = scratch(t);
  const a = makeProfile({ root: s.root });
  const b = makeProfile({ root: s.root });
  assert.notEqual(a.dir, b.dir);
  removeProfile(a);
  assert.equal(fs.existsSync(a.dir), false);
  assert.equal(seedUnchanged(b), true);
  fs.appendFileSync(b.seedPath, ' ');
  assert.equal(seedUnchanged(b), false);
  removeProfile(b);
  assertNoProfileLeft(s);
});

test('no command on the command line: usage, exit 2', () => {
  const run = spawnSync(process.execPath, [SCRIPT], { encoding: 'utf8' });
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /usage: .*test-profile\.mjs <command> \[args\.\.\.\]/i);
});
