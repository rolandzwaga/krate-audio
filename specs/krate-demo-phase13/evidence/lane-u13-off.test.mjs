// Tests for lane-u13-off.mjs (specs/krate-demo-phase13 tasks.md T048; plan §10 "U13"; SC-037).
// Run: node --test specs/krate-demo-phase13/evidence/lane-u13-off.test.mjs
// Nothing here builds, renders or loads a plugin, and the real repository is not cloned: the verdict gets planted step
// results, the checkout runs on small repositories in a temporary folder, and the pixel compare gets small PNGs there
// (decoded with the installed FFmpeg, as the lane does).
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { encodePng } from '../../../apps/krate-demo/probes/analysis/png.mjs';
import { compareFolders } from '../../krate-demo-phase11/evidence/lane-u11-off.mjs';
import { REPO_ROOT } from './lane-common.mjs';
import {
  BASE, checkoutCommands, commitsOf, configureArgs, gitEnv, judgeU13, refusal, removeBase, renderCommand, runCheckout,
  SDK_SUBMODULES, TARGETS, usageError,
} from './lane-u13-off.mjs';

const SHA = '0123456789abcdef0123456789abcdef01234567';

function scratch(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-u13-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 }));
  return dir.replaceAll('\\', '/');
}

// ---- the command line and the refusals --------------------------------------------------------------------------------

test('usageError: exactly --plugin-unloaded', () => {
  assert.equal(usageError(['--plugin-unloaded']), null);
  assert.match(usageError([]), /unloaded Seraphis from every host/);
  assert.match(usageError(['--plugin-unloaded', '--extra']), /--extra/);
  assert.match(usageError(['--extra']), /--extra/);
});

test('the script without the flag: usage, exit 2, nothing started', () => {
  const script = fileURLToPath(new URL('lane-u13-off.mjs', import.meta.url));
  for (const args of [[], ['--force']]) {
    const run = spawnSync(process.execPath, [script, ...args], { encoding: 'utf8' });
    assert.equal(run.status, 2);
    assert.equal(run.stdout, '');
    assert.match(run.stderr, /usage: node .*lane-u13-off\.mjs --plugin-unloaded/);
  }
});

test('refusal: a loaded Krate plugin, too little free space, a base folder that is already there', () => {
  const good = { loaded: [], freeBytes: 10e9, onTreeBytes: 2e9, baseExists: false };
  assert.equal(refusal(good), null);
  const loaded = [{ image: 'host.exe', pid: 12, plugin: 'gradus', module: 'Gradus.vst3' }];
  assert.match(refusal({ ...good, loaded }), /Gradus\.vst3.*host\.exe \(pid 12\)/);
  assert.match(refusal({ ...good, baseExists: true }), /F:\/tmp\/krate-demo-phase13\/base.*exists/);

  // What is needed is the measured ON tree and the checkout; the text states the measured number.
  const needed = 2e9 + 917 * 2 ** 20;
  assert.equal(refusal({ ...good, freeBytes: needed }), null);
  assert.match(refusal({ ...good, freeBytes: needed - 1 }), /free.*build\/krate-demo-probes.*1907 MB/);
});

// ---- the base checkout ------------------------------------------------------------------------------------------------

// The folder a git command works in: its -C argument.
const directoryOf = (args) => (args[0] === '-C' ? args[1] : null);

test('checkoutCommands: every command that writes a configuration has the clone as its directory', () => {
  const commands = checkoutCommands({ sha: SHA });
  const writing = commands.filter((args) => args.includes('config') || args.includes('submodule'));
  assert.equal(writing.length, 2 * 2 + 1 + SDK_SUBMODULES.length);
  for (const args of writing) {
    assert.ok([BASE, `${BASE}/extern/vst3sdk`].includes(directoryOf(args)), args.join(' '));
    assert.equal(args.some((a) => ['--global', '--system', '--file', '-f'].includes(a)), false, args.join(' '));
  }
  assert.equal(commands.some((args) => args.includes('worktree')), false);
  assert.equal(commands.filter((args) => directoryOf(args) === null).length, 1); // the clone itself
});

test('checkoutCommands: the commands of the plan, with every address on this disk', () => {
  const repo = 'F:/projects/iterum';
  const commands = checkoutCommands({ sha: SHA, repo }).map((args) => args.join(' '));
  assert.deepEqual(commands.slice(0, 5), [
    `clone --shared --no-checkout ${repo} ${BASE}`,
    `-C ${BASE} checkout --detach ${SHA}`,
    `-C ${BASE} submodule init`,
    `-C ${BASE} config submodule.extern/vst3sdk.url file:///${repo}/extern/vst3sdk`,
    `-C ${BASE} -c protocol.file.allow=always submodule update`,
  ]);
  assert.deepEqual(SDK_SUBMODULES, ['base', 'cmake', 'doc', 'pluginterfaces', 'public.sdk', 'tutorials', 'vstgui4']);
  for (const name of SDK_SUBMODULES) {
    assert.ok(commands.includes(
      `-C ${BASE}/extern/vst3sdk config submodule.${name}.url file:///${repo}/extern/vst3sdk/${name}`), name);
  }
  assert.equal(commands.at(-1), `-C ${BASE}/extern/vst3sdk -c protocol.file.allow=always submodule update`);
});

test('gitEnv: no inherited GIT_ variable, which could name the repository, and no transport but file', () => {
  const env = { Path: 'x', GIT_DIR: 'F:/projects/iterum/.git', git_work_tree: 'y', GIT_CONFIG_COUNT: '1' };
  assert.deepEqual(gitEnv(env), { Path: 'x', GIT_ALLOW_PROTOCOL: 'file' });
  assert.equal(env.GIT_DIR, 'F:/projects/iterum/.git');
});

test('commitsOf: a submodule that is not checked out at its recorded commit keeps its mark', () => {
  const [a, b, c] = ['a', 'b', 'c'].map((x) => x.repeat(40));
  assert.deepEqual(commitsOf(` ${a} base (v3.7.3-1-gaaaaaaa)\r\n+${b} cmake (heads/main)\n-${c} doc\n`),
    [`${a} base`, `+${b} cmake`, `-${c} doc`]);
});

test('runCheckout: the seven commits of the repository, whose .git/config stays as it was', (t) => {
  const dir = scratch(t);
  const git = (cwd, ...args) => {
    const run = spawnSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@example.invalid', '-c', 'commit.gpgsign=false',
      ...args], { cwd, env: gitEnv(), encoding: 'utf8' });
    assert.equal(run.status, 0, `git ${args.join(' ')}: ${run.stderr}`);
    return run.stdout.trim();
  };
  // A repository with one commit. git records the repositories already inside it (`paths`) as submodules; their published
  // addresses are not on this disk.
  const create = (folder, paths, address) => {
    fs.mkdirSync(folder, { recursive: true });
    fs.writeFileSync(`${folder}/file.txt`, path.basename(folder));
    if (paths.length > 0) {
      fs.writeFileSync(`${folder}/.gitmodules`,
        paths.map((p) => `[submodule "${p}"]\n\tpath = ${p}\n\turl = ${address}\n`).join(''));
    }
    git(folder, 'init', '--quiet');
    git(folder, 'add', '.');
    git(folder, 'commit', '--quiet', '-m', 'first');
  };
  const repo = `${dir}/repo`;
  for (const name of SDK_SUBMODULES) create(`${repo}/extern/vst3sdk/${name}`, [], '');
  create(`${repo}/extern/vst3sdk`, SDK_SUBMODULES, '../nowhere');
  create(repo, ['extern/vst3sdk'], 'https://example.invalid/vst3sdk.git');
  const sha = git(repo, 'rev-parse', 'HEAD');
  fs.writeFileSync(`${repo}/file.txt`, 'later');
  git(repo, 'commit', '--quiet', '-am', 'later');

  const config = fs.readFileSync(`${repo}/.git/config`);
  const base = `${dir}/base`;
  const commits = runCheckout({ sha, repo, base, log: `${dir}/checkout.log` });
  assert.deepEqual(commits.map((line) => line.split(' ')[1]), SDK_SUBMODULES);
  assert.equal(fs.readFileSync(`${base}/file.txt`, 'utf8'), 'repo');
  assert.equal(fs.readFileSync(`${base}/extern/vst3sdk/vstgui4/file.txt`, 'utf8'), 'vstgui4');
  assert.ok(fs.readFileSync(`${repo}/.git/config`).equals(config));

  // A second run finds the folder there: the first failing command ends it, named.
  assert.throws(() => runCheckout({ sha, repo, base, log: `${dir}/checkout.log` }), /git clone .*exit 128/);

  // Another commit in one of the seven folders of the repository is noticed.
  const moved = `${repo}/extern/vst3sdk/doc`;
  fs.writeFileSync(`${moved}/file.txt`, 'moved');
  git(moved, 'commit', '--quiet', '-am', 'moved');
  assert.throws(() => runCheckout({ sha, repo, base: `${dir}/base2`, log: `${dir}/checkout.log` }), /submodules.* doc/);
});

test('configureArgs: OFF, installs OFF, the tree inside the clone, every dependency from the existing sources', () => {
  const args = configureArgs(['catch2-src', 'catch2-build', 'nlohmann_json-src', 'pffft-subbuild'], 'F:/projects/iterum');
  assert.equal(args[args.indexOf('-S') + 1], BASE);
  assert.equal(args[args.indexOf('-B') + 1], `${BASE}/build/off`);
  assert.equal(args[args.indexOf('-G') + 1], 'Visual Studio 17 2022');
  for (const arg of ['-DKRATE_PRESENTATION_API=OFF', '-DVSTWORK_COPY_TO_VST3_FOLDER=OFF', '-DVSTWORK_INSTALL_PRESETS=OFF']) {
    assert.ok(args.includes(arg), arg);
  }
  const deps = 'F:/projects/iterum/build/windows-x64-release/_deps';
  assert.deepEqual(args.filter((a) => a.startsWith('-DFETCHCONTENT')), [
    `-DFETCHCONTENT_SOURCE_DIR_CATCH2=${deps}/catch2-src`,
    `-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${deps}/nlohmann_json-src`,
  ]);
  assert.equal(args.some((a) => a.includes('\\')), false);
});

// ---- builds and renders -----------------------------------------------------------------------------------------------

test('only the OFF build of the repository has the bundle, which installs', () => {
  assert.deepEqual(TARGETS, { base: ['seraphis_tests'], off: ['Seraphis', 'seraphis_tests'], on: ['seraphis_tests'] });
});

test('renderCommand: no build, the tree\'s own editor, a folder of its own that is never the images folder', () => {
  const outs = new Set();
  for (const [name, script, tree] of [
    ['base', `${BASE}/tools/gen-screenshots.js`, `${BASE}/build/off`],
    ['off', path.resolve(REPO_ROOT, 'tools/gen-screenshots.js'), path.resolve(REPO_ROOT, 'build/windows-x64-release')],
    ['on', path.resolve(REPO_ROOT, 'tools/gen-screenshots.js'), path.resolve(REPO_ROOT, 'build/krate-demo-probes')],
    ['baseAgain', `${BASE}/tools/gen-screenshots.js`, `${BASE}/build/off`],
  ]) {
    const args = renderCommand(name);
    assert.equal(path.resolve(args[0]), path.resolve(script));
    assert.deepEqual(args.slice(1, 4), ['seraphis', '--no-build', '--build-dir']);
    assert.equal(path.resolve(args[4]), path.resolve(tree));
    assert.equal(args[5], '--out');
    assert.ok(args[6].startsWith(`${BASE}/renders/`), args[6]);
    outs.add(args[6]);
  }
  assert.equal(outs.size, 4);
});

test('removeBase: deletes one folder, the base, by its full name', (t) => {
  const removed = [];
  removeBase((...args) => removed.push(args[0]));
  assert.deepEqual(removed, ['F:/tmp/krate-demo-phase13/base']);
  assert.equal(BASE, 'F:/tmp/krate-demo-phase13/base');

  // git writes its objects read-only; the same call must still delete them.
  const dir = path.join(scratch(t), 'clone');
  fs.mkdirSync(path.join(dir, 'objects'), { recursive: true });
  fs.writeFileSync(path.join(dir, 'objects', 'x'), '');
  fs.chmodSync(path.join(dir, 'objects', 'x'), 0o444);
  removeBase((_, options) => fs.rmSync(dir, options));
  assert.equal(fs.existsSync(dir), false);
});

// ---- the verdict ------------------------------------------------------------------------------------------------------

const row = (changed = {}) => ({ file: 'hero.png', inBase: true, inRender: true, diff: 0, error: null, ...changed });
const ok = { exitCode: 0, seedUnchanged: true };
const good = (changed = {}) => ({
  stopped: null,
  warnings: { off: { exitCode: 0 }, on: { exitCode: 0 } },
  missingBinaries: [],
  bundleCheck: { exitCode: 0 },
  pluginval: ok,
  renders: { base: ok, off: ok, on: ok, baseAgain: ok },
  comparisons: { baseAgain: [row()], off: [row()], on: [row()] },
  repoConfigUnchanged: { afterCheckout: true, atEnd: true },
  removeError: null,
  ...changed,
});

function assertFails(changed, pattern) {
  const verdict = judgeU13(good(changed));
  assert.equal(verdict.passed, false);
  assert.equal(verdict.exitCode, 1);
  assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
  assert.match(verdict.failures[0], pattern);
  assert.match(verdict.lastLine, /^lane-u13: FAIL /);
}

test('judgeU13: every result as required passes with exit 0', () => {
  assert.deepEqual(judgeU13(good()), {
    passed: true, exitCode: 0, failures: [],
    lastLine: 'lane-u13: PASS bundle check exit 0, pluginval exit 0, 1 images OFF and ON equal to the base',
  });
});

test('judgeU13: two different base renders give exit 2 and "repeat the run", whatever OFF and ON look like', () => {
  const different = [row({ file: 'card.png', diff: 3 })];
  for (const comparisons of [
    { baseAgain: different, off: [row()], on: [row()] },
    { baseAgain: different, off: different, on: different },
    { baseAgain: [row({ inRender: false, diff: null })], off: [row()], on: [row()] },
  ]) {
    const verdict = judgeU13(good({ comparisons }));
    assert.equal(verdict.passed, false);
    assert.equal(verdict.exitCode, 2);
    assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
    assert.match(verdict.lastLine, /repeat the run/);
  }
  // A failure that has nothing to do with the pixels is still named.
  const verdict = judgeU13(good({ comparisons: { baseAgain: different, off: [], on: [] }, bundleCheck: { exitCode: 1 } }));
  assert.equal(verdict.exitCode, 2);
  assert.match(verdict.lastLine, /repeat the run.*bundle check/);
});

test('judgeU13: equal base renders and one different pixel, in OFF or in ON, give exit 1', () => {
  for (const side of ['off', 'on']) {
    const comparisons = { ...good().comparisons, [side]: [row(), row({ file: 'card.png', diff: 1 })] };
    assertFails({ comparisons }, new RegExp(`${side}.*card\\.png: 1 pixel`, 'i'));
  }
});

test('the same two verdicts from real images', (t) => {
  const dir = scratch(t);
  const pixels = [10, 20, 30, 255, 40, 50, 60, 255];
  const changed = [10, 20, 31, 255, 40, 50, 60, 255];
  const render = (name, rgba) => {
    fs.mkdirSync(`${dir}/${name}`);
    fs.writeFileSync(`${dir}/${name}/hero.png`, encodePng(Uint8Array.from(rgba), 2, 1));
    return `${dir}/${name}`;
  };
  const same = [render('base', pixels), render('same', pixels)];
  const other = render('other', changed);
  const [equal, differing] = [compareFolders(...same), compareFolders(same[0], other)];
  assert.equal(judgeU13(good({ comparisons: { baseAgain: equal, off: equal, on: equal } })).exitCode, 0);
  assert.equal(judgeU13(good({ comparisons: { baseAgain: equal, off: equal, on: differing } })).exitCode, 1);
  assert.equal(judgeU13(good({ comparisons: { baseAgain: differing, off: equal, on: equal } })).exitCode, 2);
});

test('judgeU13: an image missing on one side, not comparable, or no image at all fails', () => {
  for (const side of ['off', 'on']) {
    const fails = (rows, pattern) => assertFails({ comparisons: { ...good().comparisons, [side]: rows } }, pattern);
    fails([row({ inRender: false, diff: null })], /hero\.png not rendered/);
    fails([row({ inBase: false, diff: null })], /hero\.png not in the base/);
    fails([row({ diff: null, error: 'size 1 x 1 vs 2 x 2' })], /hero\.png not compared: size 1 x 1 vs 2 x 2/);
    fails([], new RegExp(`${side}.*no image`, 'i'));
  }
  assertFails({ comparisons: { baseAgain: [], off: [], on: [] } }, /base.*no image/);
});

test('judgeU13: the OFF bundle must not hold the interface: exit 1, 2, none and not run fail', () => {
  for (const bundleCheck of [{ exitCode: 1 }, { exitCode: 2 }, { exitCode: null }, null]) {
    assertFails({ bundleCheck }, /bundle check/);
  }
});

test('judgeU13: pluginval and each render must exit 0 with an unchanged seed', () => {
  assertFails({ pluginval: { exitCode: 0xC0000005, seedUnchanged: true } }, /pluginval: exit 3221225477/);
  assertFails({ pluginval: { exitCode: 0, seedUnchanged: false } }, /pluginval.*update/);
  for (const name of ['base', 'off', 'on', 'baseAgain']) {
    const renders = (run) => ({ renders: { ...good().renders, [name]: run } });
    assertFails(renders({ exitCode: 1, seedUnchanged: true }), /render.*exit 1/);
    assertFails(renders({ exitCode: 0, seedUnchanged: false }), /render.*update/);
    assertFails(renders(null), /render.*did not run/);
  }
});

test('judgeU13: a changed .git/config, a warning, a missing binary and a folder left behind fail', () => {
  assertFails({ repoConfigUnchanged: { afterCheckout: true, atEnd: false } }, /\.git\/config/);
  assertFails({ warnings: { off: { exitCode: 0 }, on: { exitCode: 1 } } }, /ON build.*warning/);
  assertFails({ missingBinaries: ['x/y.exe'] }, /x\/y\.exe/);
  assertFails({ removeError: 'EBUSY' }, /F:\/tmp\/krate-demo-phase13\/base.*EBUSY/);
});

test('judgeU13: a run that stopped reports the reason, and still a changed .git/config', () => {
  const notRun = {
    warnings: { off: null, on: null }, bundleCheck: null, pluginval: null, comparisons: null,
    renders: { base: null, off: null, on: null, baseAgain: null },
  };
  assertFails({ ...notRun, stopped: 'OFF build of Seraphis: exit 1' }, /OFF build of Seraphis: exit 1/);
  const both = judgeU13(good({
    ...notRun, stopped: 'the checkout failed', repoConfigUnchanged: { afterCheckout: false, atEnd: false },
  }));
  assert.equal(both.exitCode, 1);
  assert.equal(both.failures.length, 2);
});
