// Tests for lane-s27-compare.mjs (specs/krate-demo-phase27 tasks.md T091; plan 10, row S27; SC-008, SC-011, SC-016).
// Run: node --test specs/krate-demo-phase27/evidence/lane-s27-compare.test.mjs
// Nothing here builds, renders or loads a plugin, and the real repository is not cloned: the rules get planted files and
// step results, and the checkout runs on small repositories in a folder of its own below the phase's scratch root.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import zlib from 'node:zlib';

import { abs, BASE_TREE, OFF_TREE, PLUGINS, SCRATCH_DIR } from './lane-common.mjs';
import * as lane from './lane-s27-compare.mjs';

const SHA = '0123456789abcdef0123456789abcdef01234567';
const OTHER = 'f'.repeat(40);
const SCRIPT = fileURLToPath(new URL('./lane-s27-compare.mjs', import.meta.url));

// A new folder of this test, deleted by its full name afterwards.
function scratch(t) {
  fs.mkdirSync(SCRATCH_DIR, { recursive: true });
  const dir = fs.mkdtempSync(path.join(SCRATCH_DIR, 'lane-s27-test-')).replaceAll('\\', '/');
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 }));
  return dir;
}

// ---- PNG files --------------------------------------------------------------------------------------------------------

// A PNG of these rows, each one its filter number and then its bytes.
function pngOf({ w, colour = 6, level = 9, text = null }, rows) {
  const chunk = (type, data) => {
    const body = Buffer.concat([Buffer.from(type, 'latin1'), data]);
    const out = Buffer.alloc(body.length + 8);
    out.writeUInt32BE(data.length, 0);
    body.copy(out, 4);
    out.writeUInt32BE(zlib.crc32(body), body.length + 4);
    return out;
  };
  const header = Buffer.alloc(13);
  header.writeUInt32BE(w, 0);
  header.writeUInt32BE(rows.length, 4);
  header[8] = 8;
  header[9] = colour;
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]), chunk('IHDR', header),
    ...(text === null ? [] : [chunk('tEXt', Buffer.from(text, 'latin1'))]),
    chunk('IDAT', zlib.deflateSync(Buffer.from(rows.flat()), { level })), chunk('IEND', Buffer.alloc(0)),
  ]);
}
const PIXELS = [10, 20, 30, 255, 40, 50, 60, 255];
// One row of two pixels, without a filter.
const image = (pixels = PIXELS, options = {}) => pngOf({ w: 2, ...options }, [[0, ...pixels]]);

test('decodePng: the five row filters', () => {
  // The expected second row, worked out by hand from the PNG specification, section 9.2.
  const above = [10, 20, 30, 40, 50, 60, 70, 80];
  const second = {
    0: [1, 2, 3, 4, 5, 6, 7, 8],
    1: [1, 2, 3, 4, 6, 8, 10, 12], //          + left
    2: [11, 22, 33, 44, 55, 66, 77, 88], //    + above
    3: [6, 12, 18, 24, 33, 42, 51, 60], //     + floor((left + above) / 2)
    4: [11, 22, 33, 44, 55, 66, 77, 88], //    + Paeth, here always the value above
  };
  for (const [filter, expected] of Object.entries(second)) {
    const { w, h, rgba } = lane.decodePng(pngOf({ w: 2 }, [[0, ...above], [Number(filter), 1, 2, 3, 4, 5, 6, 7, 8]]));
    assert.deepEqual([w, h], [2, 2]);
    assert.deepEqual([...rgba], [...above, ...expected], `filter ${filter}`);
  }
  // Paeth's other two answers: left (above equals the corner), and the corner (left 10, above 30, corner 20).
  const paeth = (first, raw) => [...lane.decodePng(pngOf({ w: 2 }, [[0, ...first], [4, ...raw]])).rgba].slice(8);
  assert.deepEqual(paeth([0, 0, 0, 0, 0, 0, 0, 0], [9, 9, 9, 9, 1, 1, 1, 1]), [9, 9, 9, 9, 10, 10, 10, 10]);
  assert.deepEqual(paeth([20, 20, 20, 20, 30, 30, 30, 30], [246, 246, 246, 246, 1, 1, 1, 1]), [10, 10, 10, 10, 21, 21, 21, 21]);
  // Bytes wrap at 256.
  assert.deepEqual([...lane.decodePng(pngOf({ w: 2 }, [[1, 250, 0, 0, 0, 10, 0, 0, 0]])).rgba], [250, 0, 0, 0, 4, 0, 0, 0]);
});

test('decodePng: what it does not read is refused, never compared', () => {
  assert.throws(() => lane.decodePng(Buffer.from('no image')), /not a PNG/);
  assert.throws(() => lane.decodePng(pngOf({ w: 2, colour: 2 }, [[0, 1, 2, 3, 4, 5, 6]])), /8-bit RGBA/);
  assert.throws(() => lane.decodePng(pngOf({ w: 3 }, [[0, 1, 2, 3, 4]])), /decoded/);
  assert.throws(() => lane.decodePng(pngOf({ w: 1 }, [[5, 1, 2, 3, 4]])), /filter 5/);
  assert.throws(() => lane.decodePng(image().subarray(0, 45)));
});

test('decodePng: a real image of the repo', () => {
  const { w, h, rgba } = lane.decodePng(fs.readFileSync(abs('plugins/seraphis/images/card.png')));
  assert.deepEqual([w, h, rgba.length], [600, 315, 600 * 315 * 4]);
  assert.ok(new Set(rgba).size > 16);
});

test('differingPixels: tolerance 0 in every channel, alpha too, and another size throws', () => {
  assert.equal(lane.differingPixels(image(), image()), 0);
  for (let i = 0; i < PIXELS.length; i++) {
    assert.equal(lane.differingPixels(image(), image(PIXELS.with(i, PIXELS[i] - 1))), 1, `byte ${i}`);
  }
  assert.equal(lane.differingPixels(image(), image(PIXELS.map((v) => v - 1))), 2);
  assert.throws(() => lane.differingPixels(image(), pngOf({ w: 1 }, [[0, 1, 2, 3, 4]])), /1 x 1/);
});

// ---- the comparison of one plugin -------------------------------------------------------------------------------------

const PRINT = 'parameters 1\nparam 1 title="A"\n';
// The files of one side; null leaves one out.
const side = (changed = {}) => ({ [lane.FINGERPRINT]: PRINT, 'hero.png': image(), 'card.png': image(), ...changed });

function compare(t, { base = side(), end = side(), baseAgain = side() } = {}) {
  const dir = scratch(t);
  for (const [name, files] of Object.entries({ base, end, baseAgain })) {
    for (const [file, content] of Object.entries(files)) {
      if (content === null) continue;
      const target = file === lane.FINGERPRINT ? lane.fingerprintFile(dir, name, 'vorago')
        : `${lane.imageFolder(dir, name, 'vorago')}/${file}`;
      fs.mkdirSync(path.dirname(target), { recursive: true });
      fs.writeFileSync(target, content);
    }
  }
  return lane.comparePlugin(dir, 'vorago');
}
const wrong = (rows) => rows.filter((r) => r.state !== 'equal').map((r) => [r.file, r.state]);

test('comparePlugin: three equal sides', (t) => {
  const rows = compare(t);
  assert.deepEqual(rows.map((r) => r.file), [lane.FINGERPRINT, 'card.png', 'hero.png']);
  assert.deepEqual(wrong(rows), []);
  assert.ok(rows.every((r) => /^[0-9a-f]{64}$/.test(r.sha256)));
});

test('comparePlugin: one changed byte in the fingerprint of the end is different', (t) => {
  assert.deepEqual(wrong(compare(t, { end: side({ [lane.FINGERPRINT]: PRINT.replace('A', 'B') }) })),
    [[lane.FINGERPRINT, 'different']]);
});

test('comparePlugin: one changed pixel at the end is different and counted', (t) => {
  const rows = compare(t, { end: side({ 'hero.png': image(PIXELS.with(2, 31)) }) });
  assert.deepEqual(wrong(rows), [['hero.png', 'different']]);
  assert.match(rows.find((r) => r.file === 'hero.png').detail, /^1 pixel/);
});

test('comparePlugin: the end is compared by its pixels, the two bases by their bytes', (t) => {
  const samePixels = image(PIXELS, { level: 0, text: 'x' });
  assert.equal(samePixels.equals(image()), false);
  assert.deepEqual(wrong(compare(t, { end: side({ 'hero.png': samePixels }) })), []);
  assert.deepEqual(wrong(compare(t, { baseAgain: side({ 'hero.png': samePixels }) })), [['hero.png', 'unstable']]);
});

test('comparePlugin: a missing file on each side', (t) => {
  assert.deepEqual(wrong(compare(t, { end: side({ 'hero.png': null }) })), [['hero.png', 'missing']]);
  assert.deepEqual(wrong(compare(t, { base: side({ 'hero.png': null }), baseAgain: side({ 'hero.png': null }) })),
    [['hero.png', 'not in the base']]);
  for (const one of ['base', 'baseAgain']) {
    assert.deepEqual(wrong(compare(t, { [one]: side({ 'hero.png': null }) })), [['hero.png', 'unstable']]);
  }
  assert.deepEqual(wrong(compare(t, { end: side({ [lane.FINGERPRINT]: null }) })), [[lane.FINGERPRINT, 'missing']]);
  const none = side({ [lane.FINGERPRINT]: null });
  assert.deepEqual(wrong(compare(t, { base: none, end: none, baseAgain: none })), [[lane.FINGERPRINT, 'not in the base']]);
});

test('comparePlugin: an image that cannot be decoded is not equal', (t) => {
  const rows = compare(t, { end: side({ 'hero.png': Buffer.from('no image') }) });
  assert.deepEqual(wrong(rows), [['hero.png', 'different']]);
  assert.match(rows.find((r) => r.file === 'hero.png').detail, /not a PNG/);
});

// ---- the cases of SC-016 ----------------------------------------------------------------------------------------------

test('selectCases: the two cases, or the parts by close order; never the short one', () => {
  const pick = (...names) => lane.selectCases('Ruinae', names);
  assert.deepEqual(pick('Ruinae_EditorWindows', 'Ruinae_EditorWindowsShort', 'Ruinae_TwoInstances'),
    { cases: ['Ruinae_EditorWindows', 'Ruinae_TwoInstances'], problems: [] });
  const parts = ['Ruinae_EditorWindows_FirstCloses', 'Ruinae_EditorWindows_SecondCloses'];
  assert.deepEqual(pick(...parts, 'Ruinae_EditorWindowsShort', 'Ruinae_TwoInstances'),
    { cases: [...parts, 'Ruinae_TwoInstances'], problems: [] });
});

test('selectCases: a missing case is a problem', () => {
  const problems = (...names) => lane.selectCases('Ruinae', names).problems;
  assert.match(problems('Ruinae_EditorWindows').join(), /Ruinae_TwoInstances missing/);
  assert.match(problems('Ruinae_EditorWindowsShort', 'Ruinae_TwoInstances').join(), /Ruinae_EditorWindows missing/);
  assert.match(problems('Ruinae_EditorWindows_FirstCloses', 'Ruinae_TwoInstances').join(), /only one part/);
  assert.match(problems('Gradus_EditorWindows', 'Gradus_TwoInstances').join(), /Ruinae_EditorWindows missing/);
  assert.equal(problems().length, 2);
});

test('caseSeconds: the sum of the lines of this case only', () => {
  const log = 'Filters: "X_EditorWindows"\r\n0.100 s: a section\r\n1.250 s: X_EditorWindows\r\n'
    + '2.500 s: X_EditorWindows\r\n9.000 s: X_EditorWindowsShort\r\nAll tests passed\r\n';
  assert.equal(lane.caseSeconds(log, 'X_EditorWindows'), 3.75);
  assert.equal(lane.caseSeconds('checked "a"0.500 s: X_TwoInstances\n', 'X_TwoInstances'), 0.5);
  assert.equal(lane.caseSeconds(log, 'X_TwoInstances'), null);
});

// ---- what is run ------------------------------------------------------------------------------------------------------

test('TARGETS: the nine test programs and no bundle', () => {
  assert.deepEqual([...lane.TARGETS].sort(), [
    'disrumpo_tests', 'gradus_tests', 'innexus_tests', 'membrum_tests', 'plugin_tests', 'profundum_tests', 'ruinae_tests',
    'seraphis_tests', 'vorago_tests',
  ]);
});

test('renderArgs: always --no-build, --build-dir and --out, and never the images of the repo', () => {
  const outs = new Set();
  for (const name of lane.SIDES) {
    for (const { folder } of PLUGINS) {
      const args = lane.renderArgs(lane.OUTPUT, name, folder);
      const isEnd = name === 'end';
      assert.equal(args[0], isEnd ? abs('tools/gen-screenshots.js') : `${BASE_TREE}/tools/gen-screenshots.js`);
      assert.equal(args[1], folder);
      assert.ok(args.includes('--no-build'));
      assert.equal(args[args.indexOf('--build-dir') + 1], isEnd ? OFF_TREE : `${BASE_TREE}/build/off`);
      const out = args[args.indexOf('--out') + 1];
      assert.ok(out.startsWith(`${BASE_TREE}/`), out);
      outs.add(out);
    }
  }
  assert.equal(outs.size, 27);
});

const emptyRecord = () => ({ sides: {}, comparisons: {}, runTimes: {} });

test('measureSides: base, end, base; per plugin the fingerprint by name, then the images', (t) => {
  const output = scratch(t);
  const calls = [];
  const record = emptyRecord();
  lane.measureSides(record, {
    output,
    run: (command, args, log, options) => {
      calls.push({ command, args, log, env: options?.env });
      return { exitCode: 0, seedUnchanged: true };
    },
  });
  assert.equal(calls.length, 3 * 9 * 2);
  assert.deepEqual(Object.keys(record.sides), ['base', 'end', 'baseAgain']);
  assert.equal(new Set(calls.map((c) => c.log)).size, calls.length);
  calls.forEach(({ command, args, env }, i) => {
    const name = lane.SIDES[Math.floor(i / 18)];
    const { folder, target, prefix } = PLUGINS[Math.floor((i % 18) / 2)];
    if (i % 2 === 0) {
      assert.equal(command, `${name === 'end' ? OFF_TREE : `${BASE_TREE}/build/off`}/bin/Release/${target}.exe`);
      assert.deepEqual(args, [`${prefix}_StateFingerprint`]);
      assert.deepEqual(env, { KRATE_STATE_FINGERPRINT_OUT: lane.fingerprintFile(output, name, folder) });
      assert.ok(fs.existsSync(path.dirname(env.KRATE_STATE_FINGERPRINT_OUT)));
    } else {
      assert.equal(command, process.execPath);
      assert.deepEqual(args, lane.renderArgs(output, name, folder));
      assert.ok(fs.existsSync(args[args.indexOf('--out') + 1]));
    }
  });
  // The double wrote no file: every plugin was compared, and none has a fingerprint.
  assert.equal(Object.keys(record.comparisons).length, 9);
  assert.deepEqual(wrong(record.comparisons.iterum), [[lane.FINGERPRINT, 'not in the base']]);
});

test('measureSides: a plugin with a failed run is not compared', (t) => {
  const record = emptyRecord();
  lane.measureSides(record, {
    output: scratch(t),
    run: (command, args) => ({ exitCode: args.includes('gradus') ? 1 : 0, seedUnchanged: true }),
  });
  assert.equal(record.comparisons.gradus, undefined);
  assert.equal(Object.keys(record.comparisons).length, 8);
});

test('measureTimes: the cases come from the listing of the OFF tree, and each one runs alone', () => {
  const calls = [];
  const logs = {};
  const record = emptyRecord();
  lane.measureTimes(record, {
    run: (command, args, log) => {
      calls.push({ command, args });
      const prefix = args.at(-1).split('_')[0];
      logs[log] = args.includes('--list-tests')
        ? `${prefix}_EditorWindows\r\n${prefix}_EditorWindowsShort\r\n${prefix}_TwoInstances\r\n`
        : `1.500 s: ${args[0]}\r\n`;
      return { exitCode: 0, seedUnchanged: true, wallS: 2, log };
    },
    readLog: (log) => logs[log],
  });
  assert.equal(calls.length, 9 * 3);
  assert.ok(calls.every(({ command }) => command.startsWith(`${OFF_TREE}/bin/Release/`)));
  const [list, first, second] = calls;
  assert.deepEqual(list.args, ['--list-tests', '--verbosity', 'quiet', 'Iterum_EditorWindows*,Iterum_TwoInstances']);
  assert.deepEqual(first.args, ['Iterum_EditorWindows', '--durations', 'yes']);
  assert.deepEqual(second.args, ['Iterum_TwoInstances', '--durations', 'yes']);
  assert.deepEqual(record.runTimes.iterum.problems, []);
  assert.deepEqual(record.runTimes.iterum.cases.map((c) => [c.name, c.seconds]),
    [['Iterum_EditorWindows', 1.5], ['Iterum_TwoInstances', 1.5]]);
});

test('runProfiled: the extra variables, the redirected profile, and a changed seed is seen', (t) => {
  const root = scratch(t);
  let env;
  const run = (command, args, log, options) => {
    env = options.env;
    return { exitCode: 0 };
  };
  assert.equal(lane.runProfiled('x', [], 'log', { root, run, env: { A_NAME: 'value' } }).seedUnchanged, true);
  assert.equal(env.A_NAME, 'value');
  assert.ok(path.resolve(env.APPDATA).startsWith(path.resolve(root)));
  const changing = (command, args, log, options) => {
    const seed = fs.readdirSync(options.env.APPDATA, { recursive: true, withFileTypes: true })
      .find((e) => e.name === 'update_state.json');
    fs.appendFileSync(path.join(seed.parentPath, seed.name), ' ');
    return { exitCode: 0 };
  };
  assert.equal(lane.runProfiled('x', [], 'log', { root, run: changing }).seedUnchanged, false);
  assert.deepEqual(fs.readdirSync(root), []); // both profiles are gone
});

// ---- the preconditions ------------------------------------------------------------------------------------------------

test('usageError: nothing or --before-w27', () => {
  assert.equal(lane.usageError([]), null);
  assert.equal(lane.usageError(['--before-w27']), null);
  assert.match(lane.usageError(['--force']), /--force/);
  assert.match(lane.usageError(['--before-w27', 'x']), /"x"/);
});

test('the script with a wrong argument: usage, exit 2, nothing started', () => {
  const run = spawnSync(process.execPath, [SCRIPT, '--force'], { encoding: 'utf8', windowsHide: true });
  assert.equal(run.status, 2);
  assert.equal(run.stdout, '');
  assert.match(run.stderr, /usage: node .*lane-s27-compare\.mjs/);
});

// Records of the lanes by name; a name that is left out has no file.
const recordsOf = (lanes) => (file) => {
  const name = /lane-(\w+)\//.exec(file)[1];
  if (!lanes[name]) throw new Error('ENOENT');
  return lanes[name];
};
const passed = { head: SHA, passed: true, lastLine: 'PASS' };

test('requireEarlierLane: W27 passed for HEAD', () => {
  assert.equal(lane.requireEarlierLane(SHA, false, recordsOf({ w27: passed })), 'W27');
  assert.equal(lane.requireEarlierLane(SHA, true, recordsOf({ w27: passed, p27: passed })), 'W27');
  assert.throws(() => lane.requireEarlierLane(SHA, false, recordsOf({ p27: passed })), /run lane W27 first/);
  assert.throws(() => lane.requireEarlierLane(SHA, false, recordsOf({ w27: { ...passed, head: OTHER } })), /run lane W27 first/);
});

test('requireEarlierLane: --before-w27 takes P27 while W27 is open, never over a red W27', () => {
  assert.equal(lane.requireEarlierLane(SHA, true, recordsOf({ p27: passed })), 'P27');
  assert.equal(lane.requireEarlierLane(SHA, true, recordsOf({ p27: passed, w27: { ...passed, head: OTHER } })), 'P27');
  assert.throws(() => lane.requireEarlierLane(SHA, true, recordsOf({})), /run lane P27 first/);
  assert.throws(() => lane.requireEarlierLane(SHA, true, recordsOf({ p27: { ...passed, passed: false } })), /P27.*did not pass/);
  assert.throws(() => lane.requireEarlierLane(SHA, true, recordsOf({ p27: passed, w27: { ...passed, passed: false } })),
    /W27.*did not pass/);
});

test('requireSameSources: the three source areas of the two bases, and one changed file refuses', () => {
  const seen = [];
  lane.requireSameSources(SHA, OTHER, (args) => { seen.push(args); return ''; });
  assert.deepEqual(seen[0].slice(0, 5), ['diff', '--name-only', SHA, OTHER, '--']);
  assert.deepEqual(seen[0].slice(5).sort(),
    [...PLUGINS.map((p) => `plugins/${p.folder}/src`), 'dsp', 'plugins/shared/src'].sort());
  assert.throws(() => lane.requireSameSources(SHA, OTHER, () => 'dsp/a.h\n'), /dsp\/a\.h/);
});

test('changedImages: changes since the phase base and new files, of the nine image folders', () => {
  const seen = [];
  const answer = (diff, others) => (args) => { seen.push(args); return args[0] === 'diff' ? diff : others; };
  assert.deepEqual(lane.changedImages(SHA, answer('', '')), []);
  assert.deepEqual(seen.map((args) => args.slice(0, args.indexOf('--')).join(' ')),
    [`diff --name-only ${SHA}`, 'ls-files --others']);
  for (const args of seen) {
    assert.deepEqual(args.slice(args.indexOf('--') + 1), PLUGINS.map((p) => `plugins/${p.folder}/images`));
  }
  assert.deepEqual(lane.changedImages(SHA, answer('plugins/vorago/images/hero.png\n', 'plugins/gradus/images/new.png\n')),
    ['plugins/vorago/images/hero.png', 'plugins/gradus/images/new.png']);
});

// ---- the base checkout ------------------------------------------------------------------------------------------------

test('checkoutCommands: only the clone gets a configuration, and every address is on this disk', () => {
  const repo = 'F:/projects/iterum';
  const commands = lane.checkoutCommands({ sha: SHA, repo });
  const directoryOf = (args) => (args[0] === '-C' ? args[1] : null);
  const writing = commands.filter((args) => args.includes('config') || args.includes('submodule'));
  assert.equal(writing.length, 5 + lane.SDK_SUBMODULES.length);
  for (const args of writing) {
    assert.ok([BASE_TREE, `${BASE_TREE}/extern/vst3sdk`].includes(directoryOf(args)), args.join(' '));
    assert.equal(args.some((a) => ['--global', '--system', '--file', '-f'].includes(a)), false, args.join(' '));
  }
  assert.equal(commands.some((args) => args.includes('worktree')), false);
  assert.deepEqual(commands[0], ['clone', '--shared', '--no-checkout', repo, BASE_TREE]);
  assert.deepEqual(commands[1], ['-C', BASE_TREE, 'checkout', '--detach', SHA]);
  for (const args of commands.filter((a) => a.includes('config'))) assert.ok(args.at(-1).startsWith(`file:///${repo}/`));
});

test('gitEnv: no inherited GIT_ variable, which could name the repository, and no transport but file', () => {
  const env = { Path: 'x', GIT_DIR: 'F:/projects/iterum/.git', git_work_tree: 'y' };
  assert.deepEqual(lane.gitEnv(env), { Path: 'x', GIT_ALLOW_PROTOCOL: 'file' });
  assert.equal(env.GIT_DIR, 'F:/projects/iterum/.git');
});

test('runCheckout: the base commit with the seven SDK folders, and the .git/config of the repository as it was', (t) => {
  const dir = scratch(t);
  const git = (cwd, ...args) => {
    const run = spawnSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@example.invalid', '-c', 'commit.gpgsign=false',
      ...args], { cwd, env: lane.gitEnv(), encoding: 'utf8', windowsHide: true });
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
  for (const name of lane.SDK_SUBMODULES) create(`${repo}/extern/vst3sdk/${name}`, [], '');
  create(`${repo}/extern/vst3sdk`, lane.SDK_SUBMODULES, '../nowhere');
  create(repo, ['extern/vst3sdk'], 'https://example.invalid/vst3sdk.git');
  const sha = git(repo, 'rev-parse', 'HEAD');
  fs.writeFileSync(`${repo}/file.txt`, 'later');
  git(repo, 'commit', '--quiet', '-am', 'later');

  const config = fs.readFileSync(`${repo}/.git/config`);
  const base = `${dir}/base`;
  const log = `${dir}/checkout.log`;
  assert.deepEqual(lane.runCheckout({ sha, repo, base, log }).map((line) => line.split(' ')[1]), lane.SDK_SUBMODULES);
  assert.equal(fs.readFileSync(`${base}/file.txt`, 'utf8'), 'repo');
  assert.equal(fs.readFileSync(`${base}/extern/vst3sdk/vstgui4/file.txt`, 'utf8'), 'vstgui4');
  assert.ok(fs.readFileSync(`${repo}/.git/config`).equals(config));

  // A second run finds the folder there: the first failing command ends it, named.
  assert.throws(() => lane.runCheckout({ sha, repo, base, log }), /git clone .*exit 128/);

  // Another commit in one of the seven folders of the repository is noticed.
  const moved = `${repo}/extern/vst3sdk/doc`;
  fs.writeFileSync(`${moved}/file.txt`, 'moved');
  git(moved, 'commit', '--quiet', '-am', 'moved');
  assert.throws(() => lane.runCheckout({ sha, repo, base: `${dir}/base2`, log }), /submodules.* doc/);
});

// ---- the verdict ------------------------------------------------------------------------------------------------------

const ok = { exitCode: 0, seedUnchanged: true };
const perPlugin = (value) => Object.fromEntries(PLUGINS.map((p) => [p.folder, value(p)]));
const equalRows = () => [lane.FINGERPRINT, 'hero.png'].map((file) => ({ file, state: 'equal', detail: null, sha256: SHA }));
const good = () => ({
  stopped: null,
  sides: Object.fromEntries(lane.SIDES.map((name) => [name, perPlugin(() => ({ fingerprint: ok, render: ok }))])),
  comparisons: perPlugin(equalRows),
  runTimes: perPlugin(({ prefix }) => ({
    list: ok, problems: [],
    cases: [`${prefix}_EditorWindows`, `${prefix}_TwoInstances`].map((name) => ({ name, seconds: 1.5, run: ok })),
  })),
  changedImages: [],
  removeErrors: [],
});

// The verdict on a good record after `change`: exactly one failure, which matches.
function assertRed(change, pattern, word = 'FAIL') {
  const record = good();
  change(record);
  const verdict = lane.judge(record);
  assert.equal(verdict.passed, false);
  assert.equal(verdict.exitCode, 1);
  assert.equal(verdict.failures.length, 1, verdict.failures.join(' | '));
  assert.match(verdict.failures[0], pattern);
  assert.ok(verdict.lastLine.startsWith(`lane-s27: ${word}`), verdict.lastLine);
}

test('takeVersions: the clone gets the version.json of every plugin, and nothing else', (t) => {
  const [repo, base] = [scratch(t), scratch(t)];
  for (const { folder } of PLUGINS) {
    for (const [dir, text] of [[repo, 'end'], [base, 'base']]) {
      fs.mkdirSync(`${dir}/plugins/${folder}`, { recursive: true });
      fs.writeFileSync(`${dir}/plugins/${folder}/version.json`, text);
      fs.writeFileSync(`${dir}/plugins/${folder}/other.txt`, text);
    }
  }
  lane.takeVersions({ repo, base });
  for (const { folder } of PLUGINS) {
    assert.equal(fs.readFileSync(`${base}/plugins/${folder}/version.json`, 'utf8'), 'end');
    assert.equal(fs.readFileSync(`${base}/plugins/${folder}/other.txt`, 'utf8'), 'base');
  }
});

test('judge: everything as required', () => {
  assert.deepEqual(lane.judge(good()), {
    passed: true, exitCode: 0, failures: [],
    lastLine: 'lane-s27: PASS 9 fingerprints and 9 images equal to the base, 18 cases, the longest 1.500 s',
  });
});

test('judge: a fingerprint, an image, a missing image', () => {
  const row = (file, state, detail = null) => (r) => {
    r.comparisons.ruinae = r.comparisons.ruinae.map((old) => (old.file === file ? { ...old, state, detail } : old));
  };
  assertRed(row(lane.FINGERPRINT, 'different', 'its bytes'), /ruinae state-fingerprint\.txt: different/);
  assertRed(row('hero.png', 'different', '1 pixel(s)'), /ruinae hero\.png: different.*1 pixel/);
  assertRed(row('hero.png', 'missing'), /ruinae hero\.png: missing/);
  assertRed(row('hero.png', 'not in the base'), /ruinae hero\.png: not in the base/);
  assertRed((r) => { r.comparisons.ruinae.pop(); }, /ruinae: no image/);
  assertRed((r) => { delete r.comparisons.ruinae; }, /ruinae: not compared/);
});

test('judge: two different base renders give NO RESULT and exit 1; another failure is still named', () => {
  const unstable = (r) => { r.comparisons.gradus[1].state = 'unstable'; };
  assertRed(unstable, /two base.*gradus hero\.png/, 'NO RESULT');
  const record = good();
  unstable(record);
  record.changedImages = ['plugins/vorago/images/hero.png'];
  const verdict = lane.judge(record);
  assert.equal(verdict.exitCode, 1);
  assert.match(verdict.lastLine, /^lane-s27: NO RESULT.*gradus hero\.png.*vorago\/images\/hero\.png/);
});

test('judge: 5 s passes, 5.1 s does not', () => {
  const seconds = (value) => (r) => { r.runTimes.membrum.cases[0].seconds = value; };
  const record = good();
  seconds(5)(record);
  assert.equal(lane.judge(record).passed, true);
  assertRed(seconds(5.1), /Membrum_EditorWindows: 5\.100 s, allowed are 5 s/);
  assertRed(seconds(null), /Membrum_EditorWindows: no time/);
});

test('judge: Disrumpo may take 20 s, and no more', () => {
  const seconds = (value) => (r) => { r.runTimes.disrumpo.cases[0].seconds = value; };
  const record = good();
  seconds(20)(record);
  assert.equal(lane.judge(record).passed, true);
  assertRed(seconds(20.1), /Disrumpo_EditorWindows.*: 20\.100 s, allowed are 20 s/);
});

test('judge: a missing case, a red case, a listing that failed, a plugin that was not measured', () => {
  assertRed((r) => { r.runTimes.iterum.problems.push('Iterum_TwoInstances missing'); }, /Iterum_TwoInstances missing/);
  assertRed((r) => { r.runTimes.iterum.cases[1].run = { exitCode: 1, seedUnchanged: true }; }, /Iterum_TwoInstances: exit 1/);
  assertRed((r) => { r.runTimes.iterum.list = { exitCode: null, seedUnchanged: true }; }, /iterum.*list.*exit null/);
  assertRed((r) => { delete r.runTimes.iterum; }, /iterum.*list.*did not run/);
});

test('judge: every run must exit 0 with an unchanged seed', () => {
  for (const name of lane.SIDES) {
    for (const kind of ['fingerprint', 'render']) {
      const run = (value) => (r) => { r.sides[name].vorago[kind] = value; delete r.comparisons.vorago; };
      assertRed(run({ exitCode: 1, seedUnchanged: true }), new RegExp(`vorago.*${kind}.*exit 1`));
      assertRed(run({ exitCode: 0, seedUnchanged: false }), /vorago.*update check/);
      assertRed(run(undefined), /vorago.*did not run/);
    }
  }
});

test('judge: changed images of the repo, a tree left behind, a stopped run', () => {
  assertRed((r) => { r.changedImages = ['plugins/vorago/images/hero.png']; }, /plugins\/vorago\/images\/hero\.png/);
  assertRed((r) => { r.removeErrors = ['EBUSY']; }, /EBUSY/);
  assertRed((r) => Object.assign(r, { stopped: 'build: exit 1', sides: {}, comparisons: {}, runTimes: {} }), /^build: exit 1$/);
});

test('treesToDelete: both after a pass, but the OFF tree stays while W27 still needs it, and nothing after a red', () => {
  assert.deepEqual(lane.treesToDelete({ passed: true, earlierLane: 'W27' }), [BASE_TREE, OFF_TREE]);
  assert.deepEqual(lane.treesToDelete({ passed: true, earlierLane: 'P27' }), [BASE_TREE]);
  assert.deepEqual(lane.treesToDelete({ passed: false, earlierLane: 'W27' }), []);
});

test('nothing is imported from another folder', () => {
  const specifiers = [...fs.readFileSync(SCRIPT, 'utf8').matchAll(/(?:\bfrom|\bimport)\s*\(?\s*'([^']+)'/g)].map((m) => m[1]);
  assert.ok(specifiers.length > 0);
  for (const s of specifiers) assert.ok(s.startsWith('node:') || s.startsWith('./'), s);
});
