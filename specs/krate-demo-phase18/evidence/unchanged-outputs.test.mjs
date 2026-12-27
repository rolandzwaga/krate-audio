// Tests for unchanged-outputs.mjs (specs/krate-demo-phase18 tasks.md T032; plan 3.9, 6, K12; SC-008).
// Run: node --test specs/krate-demo-phase18/evidence/unchanged-outputs.test.mjs
// The trees come from a planted repository with stand-ins for tsc, eslint and vitest, so the script's own command lines, its
// junction and its deletion run for real. Starts git, tar.exe and node only: no host, plugin or FFmpeg.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { INPUTS, main, OUTPUTS, removeTree } from './unchanged-outputs.mjs';

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p18-unchanged-'));
  t.after(() => {
    // The plain delete is safe here: a test that leaves a junction points it at a planted folder below `dir`.
    fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
  });
  return dir;
}

function write(dir, name, value) {
  const file = path.join(dir, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof value === 'string' ? value : JSON.stringify(value));
  return file;
}

// ---- the junction, before anything else (plan 6) ----------------------------------------------------------------------

function treeWithJunction(t) {
  const dir = tempDir(t);
  const kept = write(dir, 'real/package/index.js', 'kept\n');
  const tree = path.join(dir, 'tree');
  write(tree, 'app/file.txt', 'copied\n');
  const link = path.join(tree, 'app', 'node_modules');
  fs.symlinkSync(path.join(dir, 'real'), link, 'junction');
  assert.equal(fs.readFileSync(path.join(link, 'package', 'index.js'), 'utf8'), 'kept\n'); // it is a junction that works
  return { tree, link, kept };
}

test('removeTree: unlinks the junction, deletes the tree, and the folder behind the junction keeps its file', (t) => {
  const { tree, link, kept } = treeWithJunction(t);
  let goneBeforeDelete;
  removeTree(tree, {
    rm: (dir, options) => {
      goneBeforeDelete = fs.lstatSync(link, { throwIfNoEntry: false }) === undefined;
      fs.rmSync(dir, options);
    },
  });
  assert.equal(goneBeforeDelete, true);
  assert.equal(fs.existsSync(tree), false);
  assert.equal(fs.readFileSync(kept, 'utf8'), 'kept\n');
});

test('removeTree: a tree with a junction that is still there is not deleted', (t) => {
  const { tree, link, kept } = treeWithJunction(t);
  let deleted = false;
  assert.throws(() => removeTree(tree, { unlink: () => {}, rm: () => { deleted = true; } }),
    (err) => err.message.includes(link) && /not deleted/.test(err.message));
  assert.equal(deleted, false);
  assert.equal(fs.existsSync(path.join(tree, 'app', 'file.txt')), true);
  assert.equal(fs.readFileSync(kept, 'utf8'), 'kept\n');
});

test('removeTree: a folder that does not exist is no error', (t) => {
  removeTree(path.join(tempDir(t), 'none'));
});

// ---- a planted repository ---------------------------------------------------------------------------------------------

const APP = 'apps/krate-demo';
const EVIDENCE = 'specs/krate-demo-phase18/evidence';
const PLAN = `${APP}/src/outputs.json`; // what the stand-in for the probe writes
const PINS = `${APP}/tests/unit/pins.test.ts`;
const RULE = { trigger: 'The element does not show: a tab is not selected.', fixHint: 'Select the tab `allowed` names.' };
const NEW_RULE = { trigger: 'The element does not show: a panel covers it.', fixHint: 'Collapse "the" panel.' };

const outputNames = INPUTS.flatMap((input) => OUTPUTS.map((output) => `${input}/${output}`));
const PROBE_IN_TREE = 'tests/unit/zz-unchanged-outputs.test.ts';

// Each stand-in fails when the probe is not in place or the arguments are others than the real tool gets.
const FAKE_VITEST = `
import fs from 'node:fs';
import path from 'node:path';
if (process.argv.slice(2).join(' ') !== 'run ${PROBE_IN_TREE}' || !fs.existsSync('${PROBE_IN_TREE}')) process.exit(9);
const { rule, outputs } = JSON.parse(fs.readFileSync('src/outputs.json', 'utf8'));
if (outputs === null) { console.log('the stand-in was told to fail'); process.exit(1); }
const out = process.env.KRATE_DEMO_UNCHANGED_OUT;
if (fs.readdirSync(process.env.TEMP).length > 0) process.exit(9);
fs.writeFileSync(path.join(process.env.TEMP, 'left.txt'), '');
fs.mkdirSync(out, { recursive: true });
fs.writeFileSync(path.join(out, 'rule-texts.json'), JSON.stringify([rule.trigger, rule.fixHint]));
for (const [name, text] of Object.entries(outputs)) {
  fs.mkdirSync(path.dirname(path.join(out, name)), { recursive: true });
  fs.writeFileSync(path.join(out, name), text.replaceAll('<trigger>', rule.trigger).replaceAll('<fix>', rule.fixHint)
    .replaceAll('<fix in JSON>', JSON.stringify(rule.fixHint)).replaceAll('<temp>', process.env.TEMP));
}
`;
const fakeCheck = (flag, args) => `
const fs = require('node:fs');
if (process.argv.slice(2).join(' ') !== '${args}' || !fs.existsSync('${PROBE_IN_TREE}')) process.exit(9);
if (fs.existsSync('src/${flag}')) { console.log('${flag} says no'); process.exit(1); }
`;

const outputPlan = (change = {}, rule = RULE) => {
  const outputs = Object.fromEntries(outputNames.map((name) => [name, `${name}\nsecond line\n`]));
  return { rule, outputs: { ...outputs, ...change } };
};

const REPORT = { 'profundum/report.txt': 'fix: <fix>\nwhen: <trigger>\n', 'fixture/report.json': '{"a":<fix in JSON>}\n' };
const editRows = (...rows) => `# Edits\n\n| File | Removed lines | Reason |\n|---|---|---|\n${rows.join('\n')}\n`;

function plantRepo(t) {
  const dir = tempDir(t);
  const repo = path.join(dir, 'repo');
  const git = (...args) => execFileSync('git', ['-C', repo, '-c', 'user.name=t', '-c', 'user.email=t@example.invalid', ...args],
    { encoding: 'utf8', env: Object.fromEntries(Object.entries(process.env).filter(([k]) => !k.startsWith('GIT_'))) });
  fs.mkdirSync(repo);
  git('init', '-q');
  git('config', 'core.autocrlf', 'false');
  write(repo, '.gitignore', 'node_modules/\n');
  write(repo, PLAN, outputPlan(REPORT));
  write(repo, PINS, 'one\nexpect(two)\nthree\nfour\n');
  write(repo, 'plugins/profundum/demo/metadata.json', '{}\n');
  write(repo, 'plugins/profundum/resources/presets/Sub/One.vstpreset', 'VST3\n');
  git('add', '-A');
  git('commit', '-q', '-m', 'base');
  write(repo, `${EVIDENCE}/records/start.md`, `# Start\n\n## Phase base: ${git('rev-parse', 'HEAD').trim()}\n`);
  write(repo, `${EVIDENCE}/test-edits.md`, editRows());
  const modules = `${APP}/node_modules`;
  write(repo, `${modules}/vitest/vitest.mjs`, FAKE_VITEST);
  write(repo, `${modules}/typescript/bin/tsc`, fakeCheck('type-error', '--noEmit -p tsconfig.json'));
  write(repo, `${modules}/eslint/bin/eslint.js`, fakeCheck('lint-error', `--max-warnings 0 ${PROBE_IN_TREE}`));
  const scratch = path.join(dir, 'scratch', 'unchanged');
  const run = async (seams = {}, argv = []) => {
    const lines = [];
    const code = await main(argv, { repo, scratch, say: (line) => lines.push(line), ...seams });
    return { code, lines, text: lines.join('\n'), last: lines.at(-1) };
  };
  return { repo, git, scratch, run };
}

const modulesIntact = (repo) => fs.existsSync(path.join(repo, APP, 'node_modules', 'vitest', 'vitest.mjs'));

test('equal outputs: exit 0, both trees deleted, node_modules untouched', async (t) => {
  const { repo, git, scratch, run } = plantRepo(t);
  // An output may depend on the path of the temporary folder: both runs get the same one, empty.
  write(repo, PLAN, outputPlan({ ...REPORT, 'fixture/execution-log-view.json': '<temp>\n' }));
  git('commit', '-q', '-a', '-m', 'base');
  write(repo, `${EVIDENCE}/records/start.md`, `## Phase base: ${git('rev-parse', 'HEAD').trim()}\n`);
  const { code, last, text } = await run();
  assert.equal(code, 0, text);
  assert.match(last, /^unchanged-outputs: PASS .*21 outputs equal/);
  assert.equal(fs.existsSync(scratch), false);
  assert.equal(modulesIntact(repo), true);
});

test('what an interrupted run left behind is deleted first, its junction before its files', async (t) => {
  const { repo, scratch, run } = plantRepo(t);
  write(scratch, `now/${APP}/old.txt`, 'old\n');
  fs.symlinkSync(path.join(repo, APP, 'node_modules'), path.join(scratch, 'now', APP, 'node_modules'), 'junction');
  const { code, text } = await run();
  assert.equal(code, 0, text);
  assert.equal(modulesIntact(repo), true);
});

test('one changed byte: exit 1, naming the output and the place', async (t) => {
  const { repo, scratch, run } = plantRepo(t);
  write(repo, PLAN, outputPlan({ ...REPORT, 'fixture/catalog.json': 'fixture/catalog.json\nsecond_line\n' }));
  const { code, last, text } = await run();
  assert.equal(code, 1);
  assert.equal(last, 'unchanged-outputs: FAIL outputs');
  assert.match(text, /fixture\/catalog\.json differs in line 2/);
  assert.doesNotMatch(text, /(profundum\S*|fixture\/(?!catalog)\S*) differs/);
  assert.equal(fs.existsSync(scratch), false);
  assert.equal(modulesIntact(repo), true);
});

test('a new untracked source file and a deleted one are what the working tree has', async (t) => {
  const { repo, run } = plantRepo(t);
  fs.rmSync(path.join(repo, 'plugins/profundum/resources/presets/Sub/One.vstpreset'));
  write(repo, `${APP}/src/lint-error`, 'untracked\n');
  const { code, last, text } = await run();
  assert.equal(code, 1);
  assert.equal(last, 'unchanged-outputs: FAIL eslint');
  assert.match(text, /lint-error says no/);
});

test('changed rule texts alone: exit 0, with how many were replaced and in which output', async (t) => {
  const { repo, run } = plantRepo(t);
  write(repo, PLAN, outputPlan(REPORT, NEW_RULE));
  const { code, last, text } = await run();
  assert.equal(code, 0, text);
  assert.match(text, /profundum\/report\.txt: 2 rule texts replaced/);
  assert.match(text, /fixture\/report\.json: 1 rule text replaced/);
  assert.match(last, /3 rule texts replaced/);
});

test('one rule text more than at the base: exit 1', async (t) => {
  const { repo, run } = plantRepo(t);
  write(repo, PLAN, outputPlan({ ...REPORT, 'profundum/report.txt': 'fix: <fix>\nwhen: <trigger>\nfix: <fix>\n' }, NEW_RULE));
  const { code, text } = await run();
  assert.equal(code, 1);
  assert.match(text, /profundum\/report\.txt differs in line 3/);
});

test('an output that is missing or one too many: exit 1, in both trees too', async (t) => {
  const { repo, git, run } = plantRepo(t);
  const plan = outputPlan({ 'fixture/extra.txt': 'extra\n' });
  delete plan.outputs['profundum/compiled-plan.json'];
  write(repo, PLAN, plan);
  const { code, last, text } = await run();
  assert.equal(code, 1);
  assert.equal(last, 'unchanged-outputs: FAIL outputs');
  assert.match(text, /profundum\/compiled-plan\.json is missing \(now\)/);
  assert.match(text, /fixture\/extra\.txt is no output of the probe \(now\)/);

  // Missing in both: nothing differs, and it is still no pass.
  git('add', PLAN);
  git('commit', '-q', '-m', 'both');
  write(repo, `${EVIDENCE}/records/start.md`, `## Phase base: ${git('rev-parse', 'HEAD').trim()}\n`);
  const both = await run();
  assert.equal(both.code, 1);
  assert.match(both.text, /profundum\/compiled-plan\.json is missing \(base\)/);
});

test('a probe, tsc or eslint that fails: exit 1, naming it, with its own output', async (t) => {
  const { repo, run } = plantRepo(t);
  write(repo, `${APP}/src/type-error`, '');
  const typed = await run();
  assert.equal(typed.code, 1);
  assert.equal(typed.last, 'unchanged-outputs: FAIL tsc');
  assert.match(typed.text, /type-error says no/);
  fs.rmSync(path.join(repo, `${APP}/src/type-error`));

  write(repo, PLAN, { rule: RULE, outputs: null });
  const probed = await run();
  assert.equal(probed.code, 1);
  assert.equal(probed.last, 'unchanged-outputs: FAIL probe (now)');
  assert.match(probed.text, /told to fail/);
  assert.equal(modulesIntact(repo), true);
});

// ---- the list of test edits -------------------------------------------------------------------------------------------

test('test edits: every removed line of an existing test file is listed, and every row has its change', async (t) => {
  const { repo, run } = plantRepo(t);
  const edits = (...rows) => write(repo, `${EVIDENCE}/test-edits.md`, editRows(...rows));
  const expectRed = async (pattern) => {
    const { code, last, text } = await run();
    assert.equal(code, 1, text);
    assert.equal(last, 'unchanged-outputs: FAIL test edits');
    assert.match(text, pattern);
  };

  // An added line, a new file and a new file with lines like any other need no row.
  write(repo, PINS, 'one\nexpect(two)\nthree\nfour\nfive\n');
  write(repo, `${APP}/tests/unit/new.test.ts`, 'expect(new)\n');
  assert.equal((await run()).code, 0);

  write(repo, PINS, 'one\nthree\nchanged\n');
  await expectRed(/tests\/unit\/pins\.test\.ts: 2 removed lines and no row/);
  edits(`| ${PINS} | 1 | a reason |`);
  await expectRed(/pins\.test\.ts: the row says 1, the diff has 2/);
  edits(`| ${PINS} | 2 | a reason |`);
  const listed = await run();
  assert.equal(listed.code, 0, listed.text);
  assert.match(listed.last, /1 listed test edit/);
  edits(`| ${PINS} | 2 | a reason |`, `| ${APP}/tests/unit/other.test.ts | 1 | a reason |`);
  await expectRed(/other\.test\.ts: a row and no removed line/);
  edits(`| ${PINS} | 2 |  |`);
  await expectRed(/pins\.test\.ts \| 2 \|.* is no row/);
  edits(`| ${PINS} | 2 | a reason |`, `| ${PINS} | 2 | again |`);
  await expectRed(/pins\.test\.ts has two rows/);

  // A deleted file has lost all its lines.
  fs.rmSync(path.join(repo, PINS));
  edits();
  await expectRed(/pins\.test\.ts: 4 removed lines and no row/);
});

test('this phase\'s list of test edits has the form that the script reads', () => {
  const text = fs.readFileSync(path.join(import.meta.dirname, 'test-edits.md'), 'utf8');
  assert.match(text, /^\| File \| Removed lines \| Reason \|$/m);
});

// ---- before anything is written ---------------------------------------------------------------------------------------

test('a precondition that does not hold: exit 2, naming it, and nothing is written', async (t) => {
  const { repo, scratch, run } = plantRepo(t);
  const refused = async (pattern, seams, argv) => {
    const { code, last } = await run(seams, argv);
    assert.equal(code, 2);
    assert.match(last, /^unchanged-outputs: refused: /);
    assert.match(last, pattern);
    assert.equal(fs.existsSync(path.dirname(scratch)), false);
  };
  const windows = path.join(path.dirname(repo), 'windows');
  await refused(/System32.tar\.exe is missing/, { systemRoot: windows });
  await refused(/usage/, {}, ['--check']);

  const start = path.join(repo, EVIDENCE, 'records', 'start.md');
  const base = fs.readFileSync(start, 'utf8');
  fs.writeFileSync(start, `## Phase base: ${'0'.repeat(40)}\n`);
  await refused(/0{40} is no commit/, {});
  fs.writeFileSync(start, base);

  const edits = path.join(repo, EVIDENCE, 'test-edits.md');
  fs.renameSync(edits, `${edits}.away`);
  await refused(/test-edits\.md/, {});
  fs.renameSync(`${edits}.away`, edits);

  const eslint = path.join(repo, APP, 'node_modules', 'eslint');
  fs.renameSync(eslint, `${eslint}.away`);
  await refused(/eslint\.js is missing/, {});
});
