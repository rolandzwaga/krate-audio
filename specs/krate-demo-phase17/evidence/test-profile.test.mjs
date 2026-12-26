// Tests for test-profile.mjs (specs/krate-demo-phase17 tasks.md T001; SC-032).
// Run: node --test specs/krate-demo-phase17/evidence/test-profile.test.mjs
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
const PLUGINS = ['Profundum', 'Seraphis'];
const seedRelative = (plugin) => path.join('Krate Audio', plugin, 'update_state.json');
const seedPath = (profile, plugin) => path.join(profile.env.APPDATA, seedRelative(plugin));

// { dir, root }: a scratch directory for child scripts and reports, and the (not yet existing) profile root in it.
function scratch(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-test-profile-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return { dir, root: path.join(dir, 'root') };
}

// main() in a process of its own, with its profiles under `root` instead of F:/tmp: its output can be read here.
function wrapper({ dir, root }, command) {
  const driver = path.join(dir, 'driver.mjs');
  fs.writeFileSync(driver, `import { main } from ${JSON.stringify(pathToFileURL(SCRIPT).href)};
process.exitCode = main(process.argv.slice(2), { root: ${JSON.stringify(root)} });
`);
  return spawnSync(process.execPath, [driver, ...command], { encoding: 'utf8' });
}

// `seeds` in the child: the path of each plugin's seed, by plugin name.
function childScript({ dir }, source) {
  const file = path.join(dir, 'child.cjs');
  fs.writeFileSync(file, `const fs = require('fs'); const path = require('path');
const seeds = Object.fromEntries(${JSON.stringify(PLUGINS.map((p) => [p, seedRelative(p)]))}
  .map(([plugin, rel]) => [plugin, path.join(process.env.APPDATA, rel)]));
${source}
`);
  return file;
}

const isBelow = (dir, p) => {
  const rel = path.relative(dir, p);
  return rel !== '' && !rel.startsWith('..') && !path.isAbsolute(rel);
};
const assertNoProfileLeft = ({ root }) => assert.deepEqual(fs.readdirSync(root), []);

test('makeProfile: a new folder below the root, the three folders inside it, both plugins checked just now', (t) => {
  const s = scratch(t);
  const a = makeProfile({ root: s.root });
  const b = makeProfile({ root: s.root });
  assert.notEqual(a.dir, b.dir);
  for (const profile of [a, b]) {
    assert.ok(isBelow(s.root, profile.dir), profile.dir);
    for (const name of REDIRECTED) {
      assert.ok(isBelow(profile.dir, profile.env[name]), `${name} = ${profile.env[name]}`);
      assert.ok(fs.statSync(profile.env[name]).isDirectory());
    }
    for (const plugin of PLUGINS) {
      const epoch = JSON.parse(fs.readFileSync(seedPath(profile, plugin), 'utf8')).last_check_epoch;
      assert.ok(Number.isInteger(epoch) && Math.abs(epoch - Date.now() / 1000) <= 5, `${plugin}: ${epoch}`);
    }
  }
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
  for (const plugin of PLUGINS) {
    assert.equal(fs.readFileSync(seedPath(profile, plugin), 'utf8'), '{"last_check_epoch":1700000000}');
  }
});

for (const plugin of PLUGINS) {
  test(`seedUnchanged: true for untouched seeds, false after one byte of ${plugin}'s changed or its file is gone`, (t) => {
    const s = scratch(t);
    const profile = makeProfile({ root: s.root });
    assert.equal(seedUnchanged(profile), true);
    const file = seedPath(profile, plugin);
    const seeded = fs.readFileSync(file);
    const bytes = Buffer.from(seeded);
    bytes[bytes.length - 2] ^= 1; // the last digit of the epoch: same length, one byte different
    fs.writeFileSync(file, bytes);
    assert.equal(seedUnchanged(profile), false);
    fs.writeFileSync(file, seeded);
    assert.equal(seedUnchanged(profile), true);
    fs.rmSync(file);
    assert.equal(seedUnchanged(profile), false);
  });
}

test('the child runs in the profile, with both seeds already written', (t) => {
  const s = scratch(t);
  const report = path.join(s.dir, 'report.json');
  const child = childScript(s, `
    const read = Object.fromEntries(Object.entries(seeds).map(([p, file]) => [p, fs.readFileSync(file, 'utf8')]));
    fs.writeFileSync(process.argv[2], JSON.stringify({ env: process.env, read }));`);
  const run = wrapper(s, [process.execPath, child, report]);
  assert.equal(run.status, 0, run.stderr);
  const seen = JSON.parse(fs.readFileSync(report, 'utf8'));
  for (const name of REDIRECTED) assert.ok(isBelow(s.root, seen.env[name]), `${name} = ${seen.env[name]}`);
  for (const plugin of PLUGINS) assert.match(seen.read[plugin], /^\{"last_check_epoch":\d+\}$/);
  assertNoProfileLeft(s);
});

for (const code of [0, 3]) {
  test(`main: arguments, output and exit code ${code} pass through, and the wrapper prints nothing of its own`, (t) => {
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

// The last line of a run whose child did `source` to the seeds and exited with `code`.
function redLine(t, source, code) {
  const s = scratch(t);
  const run = wrapper(s, [process.execPath, childScript(s, `${source}
    console.log('GATE GREEN');
    process.exitCode = ${code};`)]);
  assert.equal(run.status, 1, run.stderr);
  const lines = run.stdout.trimEnd().split(/\r?\n/);
  assert.equal(lines.length, 2);
  assert.equal(lines[0], 'GATE GREEN');
  assert.match(lines[1], /^GATE RED settings:/);
  assertNoProfileLeft(s);
  return lines[1];
}

const CHANGES = {
  changed: (plugin) => `fs.writeFileSync(seeds.${plugin}, '{"last_check_epoch":1}');`,
  removed: (plugin) => `fs.rmSync(seeds.${plugin});`,
};
for (const plugin of PLUGINS) {
  for (const [what, source] of Object.entries(CHANGES)) {
    test(`main: ${plugin}'s seed ${what} by a child that exits 0: GATE RED settings names ${plugin}, exit 1`, (t) => {
      const line = redLine(t, source(plugin), 0);
      for (const name of PLUGINS) assert.equal(line.includes(name), name === plugin, line);
    });
  }
}

test('main: both seeds changed by a child that exits 3: one GATE RED settings line names both, exit 1', (t) => {
  const line = redLine(t, PLUGINS.map((plugin) => CHANGES.changed(plugin)).join('\n'), 3);
  for (const name of PLUGINS) assert.ok(line.includes(name), line);
});

test('runWithProfile reports the exit code and the seed comparison to a lane', (t) => {
  const s = scratch(t);
  const run = (source) => runWithProfile(process.execPath, [childScript(s, source)], { root: s.root });
  const clean = run('process.exitCode = 3;');
  assert.equal(clean.status, 3);
  assert.equal(clean.seedUnchanged, true);
  const touched = run(CHANGES.changed('Seraphis'));
  assert.equal(touched.status, 0);
  assert.equal(touched.seedUnchanged, false);
  assertNoProfileLeft(s);
});

test('main: a command that cannot start: a reason on stderr, exit 2, no profile left', (t) => {
  const s = scratch(t);
  const run = wrapper(s, [path.join(s.dir, 'no-such-program.exe')]);
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /cannot start .*no-such-program\.exe/);
  assertNoProfileLeft(s);
});

test('main: no command: usage, exit 2', () => {
  const run = spawnSync(process.execPath, [SCRIPT], { encoding: 'utf8' });
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /usage: .*krate-demo-phase17\/evidence\/test-profile\.mjs <command> \[args\.\.\.\]/);
});

test('removeProfile deletes only the folder it was given', (t) => {
  const s = scratch(t);
  const a = makeProfile({ root: s.root });
  const b = makeProfile({ root: s.root });
  removeProfile(a);
  assert.equal(fs.existsSync(a.dir), false);
  assert.equal(seedUnchanged(b), true);
  removeProfile(b);
  assertNoProfileLeft(s);
});

test('removeProfile refuses the root itself and every path outside it, and deletes nothing', (t) => {
  const s = scratch(t);
  const profile = makeProfile({ root: s.root });
  const outside = path.join(s.dir, 'outside');
  const sibling = `${s.root}-sibling`; // shares the root's name as a prefix
  for (const dir of [outside, sibling]) fs.mkdirSync(dir);
  const climbing = `${profile.dir}${path.sep}..${path.sep}..${path.sep}outside`;
  for (const dir of [s.root, s.dir, outside, sibling, climbing]) {
    assert.throws(() => removeProfile({ ...profile, dir }), /not a folder below/, dir);
  }
  // Without a root of its own a profile is measured against the phase's root.
  assert.throws(() => removeProfile({ dir: outside }), /not a folder below F:\/tmp\/krate-demo-phase17;/);
  for (const dir of [outside, sibling, profile.dir]) assert.ok(fs.existsSync(dir), dir);
  assert.equal(seedUnchanged(profile), true);
});
