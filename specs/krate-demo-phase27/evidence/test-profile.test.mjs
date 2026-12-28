// Tests for test-profile.mjs (specs/krate-demo-phase27 tasks.md T010; FR-064, SC-017).
// Run: node --test specs/krate-demo-phase27/evidence/test-profile.test.mjs
// Every profile root and records folder is below an fs.mkdtemp directory; the children are Node scripts, never a plugin
// or a test executable.
import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath, pathToFileURL } from 'node:url';

import { makeProfile, removeProfile, runWithProfile, seedUnchanged } from './test-profile.mjs';

const SCRIPT = fileURLToPath(new URL('./test-profile.mjs', import.meta.url));
const REPO = fileURLToPath(new URL('../../../', import.meta.url));
const REDIRECTED = ['APPDATA', 'LOCALAPPDATA', 'USERPROFILE'];
const PLUGINS = ['Iterum', 'Disrumpo', 'Ruinae', 'Innexus', 'Gradus', 'Membrum', 'Seraphis', 'Vorago', 'Profundum'];
const HEAD = '0123456789abcdef0123456789abcdef01234567';
const seedRelative = (plugin) => path.join('Krate Audio', plugin, 'update_state.json');
const seedPath = (profile, plugin) => path.join(profile.env.APPDATA, seedRelative(plugin));

// { dir, root, records }: a scratch directory for child scripts and reports, and the (not yet existing) profile root and
// records folder in it.
function scratch(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-test-profile-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return { dir, root: path.join(dir, 'root'), records: path.join(dir, 'gates') };
}

// A script that calls main() with its profiles and records in the scratch directory, so that its output can be read.
function driverScript({ dir, root, records }, options = { head: HEAD }) {
  const driver = path.join(dir, 'driver.mjs');
  fs.writeFileSync(driver, `import { main } from ${JSON.stringify(pathToFileURL(SCRIPT).href)};
process.exitCode = await main(process.argv.slice(2), ${JSON.stringify({ root, records, ...options })});
`);
  return driver;
}
const cli = (s, argv, options = {}) =>
  spawnSync(process.execPath, [driverScript(s), ...argv], { encoding: 'utf8', ...options });
const wrapper = (s, command, options) => cli(s, ['--step', '3', ...command], options);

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

function recordLines({ records }, step) {
  const text = fs.readFileSync(path.join(records, `${step}.jsonl`), 'utf8');
  assert.ok(text.endsWith('\n'));
  return text.trimEnd().split('\n').map((line) => JSON.parse(line));
}
const isBelow = (dir, p) => {
  const rel = path.relative(dir, p);
  return rel !== '' && !rel.startsWith('..') && !path.isAbsolute(rel);
};
const assertNoProfileLeft = ({ root }) => assert.deepEqual(fs.readdirSync(root), []);

test('the nine plugins are those below plugins/, by the name their update checker uses', () => {
  const plugins = path.join(REPO, 'plugins');
  const names = fs.readdirSync(plugins)
    .filter((p) => fs.existsSync(path.join(plugins, p, 'src', 'update', `${p}_update_config.h`)))
    .map((p) => {
      const src = path.join(plugins, p, 'src');
      const config = fs.readFileSync(path.join(src, 'update', `${p}_update_config.h`), 'utf8');
      assert.match(config, /\.pluginName = stringPluginName,/);
      return /#define stringPluginName "([^"]+)"/.exec(fs.readFileSync(path.join(src, 'version.h'), 'utf8'))[1];
    });
  assert.deepEqual(names.sort(), [...PLUGINS].sort());
});

test('makeProfile: a new folder below the root, the three folders inside it, nine plugins checked just now', (t) => {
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

test('seedUnchanged: true for untouched seeds, false when one byte of any plugin\'s changed or its file is gone', (t) => {
  const s = scratch(t);
  const profile = makeProfile({ root: s.root });
  assert.equal(seedUnchanged(profile), true);
  for (const plugin of PLUGINS) {
    const file = seedPath(profile, plugin);
    const seeded = fs.readFileSync(file);
    const bytes = Buffer.from(seeded);
    bytes[bytes.length - 2] ^= 1; // the last digit of the epoch: same length, one byte different
    fs.writeFileSync(file, bytes);
    assert.equal(seedUnchanged(profile), false, plugin);
    fs.rmSync(file);
    assert.equal(seedUnchanged(profile), false, plugin);
    fs.writeFileSync(file, seeded);
    assert.equal(seedUnchanged(profile), true, plugin);
  }
});

test('the child runs in the profile, with all seeds already written', (t) => {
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
  test(`main: arguments, output bytes and exit code ${code} pass through, and the wrapper prints nothing itself`, (t) => {
    const s = scratch(t);
    const child = childScript(s, `
      process.stdout.write('out ' + JSON.stringify(process.argv.slice(3)) + '\\r\\n');
      process.stdout.write(Buffer.from([0xc3, 0xa9, 0xff, 0x00, 0x0a])); // not valid UTF-8 as a whole
      process.stdout.write('x'.repeat(300000) + '\\nno newline at the end');
      process.stderr.write(Buffer.from([0x65, 0xfe, 0x0a]));
      process.exitCode = Number(process.argv[2]);`);
    const args = ['a b', '[presentation]~[long]', '--flag', '--step', 'quote"d'];
    const run = wrapper(s, [process.execPath, child, String(code), ...args], { encoding: 'buffer' });
    assert.equal(run.status, code);
    assert.ok(run.stdout.equals(Buffer.concat([
      Buffer.from(`out ${JSON.stringify(args)}\r\n`), Buffer.from([0xc3, 0xa9, 0xff, 0x00, 0x0a]),
      Buffer.from(`${'x'.repeat(300000)}\nno newline at the end`),
    ])));
    assert.ok(run.stderr.equals(Buffer.from([0x65, 0xfe, 0x0a])));
    assert.equal(recordLines(s, '3')[0].lastLine, 'no newline at the end');
    assertNoProfileLeft(s);
  });
}

test('main: output arrives while the child still runs', (t) => {
  const s = scratch(t);
  const seen = path.join(s.dir, 'seen');
  // The child exits 0 only when the reader of the wrapper's output answered its first line; it gives up after 20 s.
  const child = childScript(s, `
    const answered = () => fs.existsSync(${JSON.stringify(seen)});
    const end = Date.now() + 20000;
    console.log('first');
    const timer = setInterval(() => {
      if (!answered() && Date.now() < end) return;
      clearInterval(timer);
      process.exitCode = answered() ? 0 : 4;
    }, 20);`);
  const reader = path.join(s.dir, 'reader.cjs');
  fs.writeFileSync(reader, `const child = require('child_process').spawn(process.execPath, process.argv.slice(2));
child.stdout.on('data', () => require('fs').writeFileSync(${JSON.stringify(seen)}, ''));
child.on('close', (code) => { process.exitCode = code; });
`);
  const run = spawnSync(process.execPath, [reader, driverScript(s), '--step', '3', process.execPath, child]);
  assert.equal(run.status, 0);
});

// The last line of a run whose child did `source` to the seeds and exited with `code`; its record says the same.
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
  assert.deepEqual(recordLines(s, '3').map(({ exit, lastLine }) => [exit, lastLine]), [[1, lines[1]]]);
  assertNoProfileLeft(s);
  return lines[1];
}

const CHANGES = {
  changed: (plugin) => `fs.writeFileSync(seeds.${plugin}, '{"last_check_epoch":1}');`,
  removed: (plugin) => `fs.rmSync(seeds.${plugin});`,
};
for (const [what, plugin] of [['changed', 'Vorago'], ['removed', 'Gradus']]) {
  test(`main: ${plugin}'s seed ${what} by a child that exits 0: GATE RED settings names ${plugin}, exit 1`, (t) => {
    const line = redLine(t, CHANGES[what](plugin), 0);
    for (const name of PLUGINS) assert.equal(line.includes(name), name === plugin, line);
  });
}

test('main: all seeds changed by a child that exits 3: one GATE RED settings line names all, exit 1', (t) => {
  const line = redLine(t, PLUGINS.map((plugin) => CHANGES.changed(plugin)).join('\n'), 3);
  for (const name of PLUGINS) assert.ok(line.includes(name), line);
});

test('main: after output without a final newline the GATE RED settings line is still a line of its own', (t) => {
  const s = scratch(t);
  const run = wrapper(s, [process.execPath, childScript(s, `${CHANGES.changed('Iterum')}
    process.stdout.write('GATE GREEN');`)]);
  assert.equal(run.status, 1);
  assert.match(run.stdout, /^GATE GREEN\nGATE RED settings: .*\n$/);
});

test('main: each run appends one line { step, head, command, exit, lastLine }', (t) => {
  const s = scratch(t);
  const child = childScript(s, `
    console.log(process.argv[2] + '\\n  \\n');
    console.error('a warning');
    process.exitCode = Number(process.argv[3]);`);
  wrapper(s, [process.execPath, child, 'GATE RED one', '1']);
  wrapper(s, [process.execPath, child, 'GATE GREEN two', '0']);
  // An argument with a space is quoted in the record; the paths may have one too.
  const quoted = (arg) => (arg.includes(' ') ? `"${arg}"` : arg);
  const command = (line, code) => `${quoted(process.execPath)} ${quoted(child)} "${line}" ${code}`;
  assert.deepEqual(recordLines(s, '3'), [
    { step: '3', head: HEAD, command: command('GATE RED one', 1), exit: 1, lastLine: 'GATE RED one' },
    { step: '3', head: HEAD, command: command('GATE GREEN two', 0), exit: 0, lastLine: 'GATE GREEN two' },
  ]);
  assert.deepEqual(fs.readdirSync(s.records), ['3.jsonl']);
});

test('main: lastLine is stderr\'s last line when stdout is empty, and "" when there is no output', (t) => {
  const s = scratch(t);
  wrapper(s, [process.execPath, childScript(s, 'console.error("one"); console.error("two"); process.exitCode = 5;')]);
  wrapper(s, [process.execPath, childScript(s, '')]);
  assert.deepEqual(recordLines(s, '3').map(({ exit, lastLine }) => [exit, lastLine]), [[5, 'two'], [0, '']]);
});

test('main: without a head from the caller the record holds git\'s HEAD', (t) => {
  let head;
  try {
    head = execFileSync('git', ['rev-parse', 'HEAD'], { cwd: REPO, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] });
  } catch {
    t.skip('not a git checkout');
    return;
  }
  const s = scratch(t);
  const run = spawnSync(process.execPath, [driverScript(s, {}), '--step', '3', process.execPath, childScript(s, '')]);
  assert.equal(run.status, 0);
  assert.equal(recordLines(s, '3')[0].head, head.trim());
});

test('main: the step comes from --step, else from current-step', (t) => {
  const s = scratch(t);
  const command = [process.execPath, childScript(s, '')];
  fs.mkdirSync(s.records);
  fs.writeFileSync(path.join(s.records, 'current-step'), '7\r\n');
  assert.equal(cli(s, command).status, 0);
  assert.equal(cli(s, ['--step', '5a', ...command]).status, 0);
  assert.deepEqual(fs.readdirSync(s.records).sort(), ['5a.jsonl', '7.jsonl', 'current-step']);
  assert.equal(recordLines(s, '7')[0].step, '7');
  assert.equal(recordLines(s, '5a')[0].step, '5a');
});

// A command line that must start nothing: exit 2, a reason, no child, no profile, no record. `argvOf` gets a command
// that would leave a mark.
function refused(t, argvOf, reason, currentStep) {
  const s = scratch(t);
  const mark = path.join(s.dir, 'started');
  const command = [process.execPath, childScript(s, `fs.writeFileSync(${JSON.stringify(mark)}, '');`)];
  fs.mkdirSync(s.records);
  if (currentStep !== undefined) fs.writeFileSync(path.join(s.records, 'current-step'), currentStep);
  const before = fs.readdirSync(s.records);
  const run = cli(s, argvOf(command));
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, reason);
  assert.equal(fs.existsSync(mark), false);
  assert.equal(fs.existsSync(s.root), false);
  assert.deepEqual(fs.readdirSync(s.records), before);
}
const USAGE = /usage: .*krate-demo-phase27\/evidence\/test-profile\.mjs \[--step <n>\] <command> \[args\.\.\.\]/;
test('main: neither --step nor current-step: exit 2', (t) => refused(t, (c) => c, /no step/));
test('main: an empty current-step: exit 2', (t) => refused(t, (c) => c, /no step/, '\n'));
test('main: --step is not a step number: exit 2', (t) => refused(t, (c) => ['--step', '../3', ...c], /"\.\.\/3" is not a step/));
test('main: current-step is not a step number: exit 2', (t) => refused(t, (c) => c, /"x" is not a step/, 'x'));
test('main: --step without a value: exit 2, current-step is not used', (t) => refused(t, () => ['--step'], USAGE, '3'));
test('main: no command: exit 2', (t) => refused(t, () => [], USAGE, '3'));
test('main: a step but no command: exit 2', (t) => refused(t, () => ['--step', '3'], USAGE));

test('main: a command that cannot start: a reason on stderr, exit 2, no profile left, no record', (t) => {
  const s = scratch(t);
  const run = wrapper(s, [path.join(s.dir, 'no-such-program.exe')]);
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /cannot start .*no-such-program\.exe/);
  assert.equal(fs.existsSync(s.records), false);
  assertNoProfileLeft(s);
});

test('runWithProfile reports exit code, seed comparison and piped output to a lane, and writes no record', (t) => {
  const s = scratch(t);
  const run = (source, options) =>
    runWithProfile(process.execPath, [childScript(s, source)], { root: s.root, records: s.records, ...options });
  const clean = run('process.exitCode = 3;');
  assert.equal(clean.status, 3);
  assert.equal(clean.seedUnchanged, true);
  const touched = run(CHANGES.changed('Seraphis'));
  assert.equal(touched.status, 0);
  assert.equal(touched.seedUnchanged, false);
  assert.deepEqual(touched.changedPlugins, ['Seraphis']);
  const piped = run('console.log("out"); console.error("err");', { stdio: 'pipe' });
  assert.equal(String(piped.stdout), 'out\n');
  assert.equal(String(piped.stderr), 'err\n');
  assert.equal(fs.existsSync(s.records), false);
  assertNoProfileLeft(s);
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
  assert.throws(() => removeProfile({ dir: outside }), /not a folder below F:\/tmp\/krate-demo-phase27;/);
  for (const dir of [outside, sibling, profile.dir]) assert.ok(fs.existsSync(dir), dir);
  assert.equal(seedUnchanged(profile), true);
});
