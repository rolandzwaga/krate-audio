// Tests for nothing-moved.mjs (specs/krate-demo-phase27 tasks.md T092): the seeded negatives of FR-060.
// Run: node --test specs/krate-demo-phase27/evidence/nothing-moved.test.mjs
// Each case changes a small git repository of its own below the phase's scratch root, which holds one file per path of
// FR-060. This repository is read for the text of FR-060 only.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import test, { after, before } from 'node:test';

import { abs, PLUGINS, SCRATCH_DIR } from './lane-common.mjs';
import {
  ABSENT, APPROVED, main, movedNames, nothingMoved, PLUGIN_PATHS, PRESET_MANAGER, protectedPaths, SHARED_PATHS,
} from './nothing-moved.mjs';

const MARKER = '    // editor-window-ok: the ids must differ in the whole process';
const PRESET_TEXT = ['int nextId() {', '    static int counter{0};', '    return ++counter;', '}', ''];
const HEADER = 'plugins/shared/src/presentation/contract.h';
const HEADER_TEXT = ['struct Contract {', '    int activeEditor_;', '    int other_; // see activeEditor_', '};', ''];
const MOVED = [
  '| old name | plugin | named in (P19 or P20 file) | replacement |', '|---|---|---|---|',
  '| `Contract::activeEditor_` | shared | `specs/krate-demo-phase19/spec.md:1` | `Contract::newestEditor_` |', '',
].join('\n');

let root;
let seed;
let base;

// Without the GIT_* variables of a hook, so that no command can reach another repository.
const env = Object.fromEntries(Object.entries(process.env).filter(([name]) => !name.startsWith('GIT_')));

function git(repo, ...args) {
  const r = spawnSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@example.invalid', '-c', 'commit.gpgsign=false', ...args],
    { cwd: repo, env, encoding: 'utf8', windowsHide: true });
  assert.equal(r.status, 0, `git ${args.join(' ')}: ${r.stderr}`);
  return r.stdout;
}

function write(repo, file, text) {
  const full = path.join(repo, file);
  fs.mkdirSync(path.dirname(full), { recursive: true });
  fs.writeFileSync(full, Array.isArray(text) ? text.join('\n') : text);
}

before(() => {
  fs.mkdirSync(SCRATCH_DIR, { recursive: true });
  root = fs.mkdtempSync(path.join(SCRATCH_DIR, 'nothing-moved-test-'));
  seed = path.join(root, 'seed');
  fs.mkdirSync(seed);
  git(seed, 'init', '-q', '--template=');
  git(seed, 'config', 'core.autocrlf', 'false');
  for (const p of protectedPaths()) {
    if (!ABSENT.includes(p)) write(seed, path.posix.extname(p) ? p : `${p}/file.txt`, 'one\ntwo\n');
  }
  write(seed, PRESET_MANAGER, PRESET_TEXT);
  write(seed, HEADER, HEADER_TEXT);
  write(seed, 'plugins/vorago/resources/editor.uidesc', '<vstgui-ui-description version="1"/>\n');
  write(seed, 'plugins/vorago/src/controller/controller.cpp', 'int a;\n');
  git(seed, 'add', '-A');
  git(seed, 'commit', '-q', '-m', 'base');
  git(seed, 'gc', '-q'); // one pack instead of a file per object: each case copies the folder
  base = git(seed, 'rev-parse', 'HEAD').trim();
});

after(() => fs.rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 }));

// A copy of the seeded repository with the planted `files` ({ path: text, or null to delete it }).
function planted(files = {}) {
  const repo = fs.mkdtempSync(path.join(root, 'case-'));
  fs.cpSync(seed, repo, { recursive: true });
  for (const [file, text] of Object.entries(files)) {
    if (text === null) fs.rmSync(path.join(repo, file));
    else write(repo, file, text);
  }
  return repo;
}
const failuresOf = (repo, options = {}) => nothingMoved({ repo, base, moved: '', ...options });

// One failure, and it names the file.
function assertRed(failures, file) {
  assert.equal(failures.length, 1, failures.join('\n'));
  assert.ok(failures[0].includes(file), failures[0]);
}
const inserted = (lines, at, ...added) => lines.toSpliced(at, 0, ...added);

// ---- the paths --------------------------------------------------------------------------------------------------------

test('the paths are those of FR-060', () => {
  const spec = fs.readFileSync(abs('specs/krate-demo-phase27/spec.md'), 'utf8').split(/\r?\n/);
  const start = spec.findIndex((line) => line.startsWith('- **FR-060.'));
  const names = (line) => [...line.matchAll(/`([^`]+)`/g)].map((m) => m[1].replace(/\/$/, ''));
  assert.match(spec[start + 1], /^ {2}- Each plugin: /);
  assert.deepEqual(names(spec[start + 1]).filter((n) => n !== 'editor.uidesc').sort(), [...PLUGIN_PATHS].sort());
  assert.match(spec[start + 2], /^ {2}- Shared: /);
  const shared = names(spec[start + 2]).filter((n) => !/\.(cpp|md)$/.test(n)).flatMap((n) => {
    const m = /^(.*)\{(.*)\}$/.exec(n);
    return m ? m[2].split(',').map((part) => m[1] + part) : [n];
  });
  assert.deepEqual(shared.sort(), [...SHARED_PATHS].sort());
});

test('every plugin has every path, and the approval references are among them', () => {
  const paths = protectedPaths();
  assert.equal(paths.length, 9 * PLUGIN_PATHS.length + SHARED_PATHS.length + 1);
  assert.ok(paths.includes(APPROVED));
  for (const { folder } of PLUGINS) assert.ok(paths.includes(`plugins/${folder}/version.json`));
  for (const p of ABSENT) assert.ok(paths.includes(p), p);
});

// ---- green ------------------------------------------------------------------------------------------------------------

test('nothing changed: green', () => assert.deepEqual(failuresOf(planted()), []));

test('a change outside the paths is not looked at', () => {
  assert.deepEqual(failuresOf(planted({ 'plugins/vorago/src/controller/controller.cpp': 'int b;\n' })), []);
});

// ---- the seeded negatives ---------------------------------------------------------------------------------------------

const NEGATIVES = {
  'a parameter line': ['plugins/ruinae/src/parameters/file.txt', 'one\nregisterParam(1);\ntwo\n'],
  'one byte of an editor.uidesc': ['plugins/vorago/resources/editor.uidesc', '<vstgui-ui-description version="2"/>\n'],
  'a version.json': ['plugins/gradus/version.json', 'one\nthree\n'],
  'a parameter ID': ['plugins/iterum/src/plugin_ids.h', 'one\n'],
  'an image': ['plugins/membrum/images/file.txt', Buffer.from([0, 1, 2])],
  'a DSP file': ['dsp/file.txt', 'one\n'],
  'an approval reference': [`${APPROVED}/file.txt`, 'one\n'],
  'a deleted file': ['plugins/seraphis/src/engine/file.txt', null],
  'a new file': ['plugins/profundum/src/processor/new.cpp', 'int a;\n'],
};
for (const [name, [file, text]] of Object.entries(NEGATIVES)) {
  test(`${name}: red, uncommitted`, () => assertRed(failuresOf(planted({ [file]: text })), file));
  test(`${name}: red, committed`, () => {
    const repo = planted({ [file]: text });
    git(repo, 'add', '-A');
    git(repo, 'commit', '-q', '-m', 'planted');
    assertRed(failuresOf(repo), file);
  });
}

test('version.json: a new version is allowed, any other line is red', () => {
  const file = 'plugins/vorago/version.json';
  const text = (version, name) => `{\n  "version": "${version}",\n  "name": "${name}"\n}\n`;
  const repo = planted({ [file]: text('1.0.0', 'Vorago') });
  git(repo, 'add', '-A');
  git(repo, 'commit', '-q', '-m', 'with a version');
  const from = git(repo, 'rev-parse', 'HEAD').trim();
  write(repo, file, text('1.0.1', 'Vorago'));
  assert.deepEqual(failuresOf(repo, { base: from }), []);
  write(repo, file, text('1.0.1', 'Other'));
  assertRed(failuresOf(repo, { base: from }), file);
});

test('a staged change that the working tree no longer holds: red', () => {
  const file = 'plugins/gradus/version.json';
  const repo = planted({ [file]: 'one\nthree\n' });
  git(repo, 'add', file);
  write(repo, file, 'one\ntwo\n');
  assertRed(failuresOf(repo), file);
});

// ---- the marker in preset_manager.cpp ---------------------------------------------------------------------------------

test('preset_manager.cpp: the one marker comment is allowed, uncommitted and committed', () => {
  const repo = planted({ [PRESET_MANAGER]: inserted(PRESET_TEXT, 1, MARKER) });
  assert.deepEqual(failuresOf(repo), []);
  git(repo, 'commit', '-q', '-a', '-m', 'marker');
  assert.deepEqual(failuresOf(repo), []);
});

const PRESET_NEGATIVES = {
  'a second line next to the marker': inserted(PRESET_TEXT, 1, MARKER, '    // another comment'),
  'a second marker elsewhere': inserted(inserted(PRESET_TEXT, 1, MARKER), 4, MARKER),
  'a changed line besides the marker': inserted(PRESET_TEXT, 1, MARKER).with(3, '    return counter++;'),
  'a removed line besides the marker': inserted(PRESET_TEXT, 1, MARKER).toSpliced(3, 1),
  'a comment without the marker': inserted(PRESET_TEXT, 1, '    // a comment'),
  'a marker without a reason': inserted(PRESET_TEXT, 1, '    // editor-window-ok:'),
  'code in front of the marker': inserted(PRESET_TEXT, 1, '    static int b; // editor-window-ok: a reason'),
  'a marker that swallows the next line': inserted(PRESET_TEXT, 1, `${MARKER} \\`),
  'the marker behind the present line': PRESET_TEXT.with(1, `${PRESET_TEXT[1]} // editor-window-ok: a reason`),
};
for (const [name, lines] of Object.entries(PRESET_NEGATIVES)) {
  test(`preset_manager.cpp, ${name}: red`, () => {
    assertRed(failuresOf(planted({ [PRESET_MANAGER]: lines })), PRESET_MANAGER);
  });
}

test('the marker comment in another file of the paths: red', () => {
  const file = 'plugins/shared/src/midi/file.txt';
  assertRed(failuresOf(planted({ [file]: `one\n${MARKER}\ntwo\n` })), file);
});

// ---- the renames in presentation/ -------------------------------------------------------------------------------------

const renamed = HEADER_TEXT.map((line) => line.replaceAll('activeEditor_', 'newestEditor_'));

test('movedNames reads the rows whose two cells are one name each', () => {
  assert.deepEqual(movedNames(MOVED), [['activeEditor_', 'newestEditor_']]);
  assert.deepEqual(movedNames('| `poll()` | shared | x | `tick()` |\r\n'), [['poll', 'tick']]);
  assert.deepEqual(movedNames('| `CachedViewRegistry` | ruinae | x | gone; `ViewSlot` does its work |\n'), []);
  assert.deepEqual(movedNames('| old name | plugin | named in (P19 or P20 file) | replacement |\n|---|---|---|---|\n'), []);
});

test('a listed rename in presentation/: green', () => {
  assert.deepEqual(failuresOf(planted({ [HEADER]: renamed }), { moved: MOVED }), []);
});

test('the same rename, not listed: red', () => assertRed(failuresOf(planted({ [HEADER]: renamed })), HEADER));

const RENAME_NEGATIVES = {
  'another word of the line changed too': renamed.with(1, '    long newestEditor_;'),
  'an added line': inserted(renamed, 3, '    int added_;'),
  'a removed line': renamed.toSpliced(2, 1),
  'only the spacing changed': HEADER_TEXT.with(1, '    int  activeEditor_;'),
  'a longer name that holds the old one': HEADER_TEXT.with(1, '    int newestEditor_2;'),
  'the last line break': HEADER_TEXT.slice(0, -1),
};
for (const [name, lines] of Object.entries(RENAME_NEGATIVES)) {
  test(`presentation/, ${name}: red`, () => {
    assertRed(failuresOf(planted({ [HEADER]: lines }), { moved: MOVED }), HEADER);
  });
}

test('a listed rename outside presentation/: red', () => {
  const file = 'plugins/shared/src/preset/names.h';
  const repo = planted({ [file]: HEADER_TEXT });
  git(repo, 'add', '-A');
  git(repo, 'commit', '-q', '-m', 'second base');
  const second = git(repo, 'rev-parse', 'HEAD').trim();
  write(repo, file, renamed);
  assertRed(failuresOf(repo, { base: second, moved: MOVED }), file);
});

// ---- the paths that a plugin does not have ----------------------------------------------------------------------------

test('a path that the base does not have must be on the list, and one on the list must be missing', () => {
  const [first, ...others] = ABSENT;
  assertRed(failuresOf(planted(), { absent: others }), first);
  assertRed(failuresOf(planted(), { absent: [...ABSENT, 'plugins/vorago/version.json'] }), 'plugins/vorago/version.json');
});

test('a path on the list that this phase made: red', () => {
  const file = `${ABSENT.find((p) => !path.posix.extname(p))}/new.h`;
  assertRed(failuresOf(planted({ [file]: 'int a;\n' })), file);
});

// ---- the command line -------------------------------------------------------------------------------------------------

test('main: 0 when nothing moved, 1 with the file named, 2 when it cannot compare', (t) => {
  const lines = [];
  t.mock.method(console, 'log', (line) => lines.push(line));
  t.mock.method(console, 'error', (line) => lines.push(line));
  assert.equal(main([], { repo: planted(), base, moved: '' }), 0);
  assert.match(lines.at(-1), /^NOTHING MOVED PASS/);
  for (const p of ABSENT) assert.ok(lines.some((line) => line.includes(p)), `${p} is skipped silently`);
  const file = 'plugins/gradus/version.json';
  assert.equal(main([], { repo: planted({ [file]: 'x' }), base, moved: '' }), 1);
  assert.match(lines.at(-1), /^NOTHING MOVED FAIL/);
  assert.ok(lines.some((line) => line.includes(file)));
  assert.equal(main([], { repo: planted(), base: 'f'.repeat(40), moved: '' }), 2);
  assert.equal(main(['--base', 'HEAD'], { repo: planted(), base, moved: '' }), 2);
});
