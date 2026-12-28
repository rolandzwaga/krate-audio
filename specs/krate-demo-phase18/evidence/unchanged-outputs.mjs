// Krate Demo Phase 18: nothing else moved (FR-017, SC-008; plan 3.9).
//   node specs/krate-demo-phase18/evidence/unchanged-outputs.mjs
//
// 1. Outputs. Two trees with one layout, the phase base and the working tree, both with the application's real
//    node_modules behind a junction. In the second one tsc and eslint judge the probe (unchanged-outputs.probe.ts), which no
//    configuration of the application reaches. Then the probe runs in both and writes seven outputs for each of three
//    inputs. The two rule texts that this phase changes are replaced by one word; after that every pair is equal byte
//    for byte.
// 2. Test edits. Every line removed from a test file of the phase base is covered by a row of test-edits.md, and every
//    row has its removed lines.
//
// Exit 0: both hold. 1: a check failed; the last line names it. 2: usage or a precondition, and nothing was written. The
// trees lie in F:/tmp/krate-demo-phase18/unchanged/, which this script makes and deletes. No host, plugin or window.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { abs, errText, git, phaseBase18, SCRATCH_18 } from './lane-common.mjs';

const EVIDENCE = 'specs/krate-demo-phase18/evidence';
const TEST_EDITS = `${EVIDENCE}/test-edits.md`;
const APP = 'apps/krate-demo';
const TESTS = `${APP}/tests`;
const PATHS = [APP, 'plugins/profundum/demo', 'plugins/profundum/resources/presets'];
const PROBE = path.join(import.meta.dirname, 'unchanged-outputs.probe.ts');
const PROBE_IN_TREE = 'tests/unit/zz-unchanged-outputs.test.ts';

const VITEST = 'node_modules/vitest/vitest.mjs';
const TSC = 'node_modules/typescript/bin/tsc';
const ESLINT = 'node_modules/eslint/bin/eslint.js';

/** What the probe writes: `<input>/<output>` for each pair, and RULE_TEXTS. */
export const INPUTS = Object.freeze(['profundum', 'profundum-presentation', 'fixture']);
export const OUTPUTS = Object.freeze(['sidecar-hash.txt', 'authoring-view.json', 'catalog.json', 'report.json', 'report.txt',
  'compiled-plan.json', 'execution-log-view.json']);
const RULE_TEXTS = 'rule-texts.json';
const REPLACEMENT = '<rule text>';

const HANG_GUARD_MS = 10 * 60_000; // no timing bar
const TAIL_LINES = 40;

const plural = (n, what) => `${n} ${what}${n === 1 ? '' : 's'}`;

// ---- deleting a tree with a junction ----------------------------------------------------------------------------------

function linksBelow(dir) {
  return fs.readdirSync(dir, { withFileTypes: true }).flatMap((entry) => {
    const at = path.join(dir, entry.name);
    if (entry.isSymbolicLink()) return [at]; // a junction too
    return entry.isDirectory() ? linksBelow(at) : [];
  });
}

/**
 * Deletes a tree: every junction in it first, by itself, and the tree only when a second look finds none, so that the
 * folder behind a junction cannot be emptied. The seams are for the tests.
 */
export function removeTree(dir, { unlink = fs.unlinkSync, rm = fs.rmSync } = {}) {
  if (!fs.existsSync(dir)) return;
  for (const link of linksBelow(dir)) unlink(link);
  const left = linksBelow(dir);
  if (left.length > 0) throw new Error(`${dir} is not deleted: still a link: ${left.join(', ')}`);
  rm(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
}

// ---- the two trees ----------------------------------------------------------------------------------------------------

function run(command, args, { cwd, env = process.env }) {
  const r = spawnSync(command, args, { cwd, env, encoding: 'utf8', windowsHide: true, timeout: HANG_GUARD_MS, maxBuffer: 64 << 20 });
  const output = [r.stdout, r.stderr, r.error?.message].filter(Boolean).join('\n').trimEnd();
  return { ok: r.status === 0, output: output.split(/\r?\n/).slice(-TAIL_LINES).join('\n') };
}

const required = ({ ok, output }, what) => {
  if (!ok) throw new Error(`${what} failed: ${output}`);
};

function makeBaseTree({ repo, scratch, base, tar }) {
  const tree = path.join(scratch, 'base');
  const archive = path.join(scratch, 'base.tar');
  fs.mkdirSync(tree);
  if (git(['-C', repo, 'archive', '--format=tar', `--output=${archive}`, base, ...PATHS]).status !== 0) {
    throw new Error(`git archive of ${base} failed`);
  }
  required(run(tar, ['-xf', archive, '-C', tree], { cwd: scratch }), 'tar.exe');
  return tree;
}

function makeNowTree({ repo, scratch }) {
  const tree = path.join(scratch, 'now');
  const { status, stdout } = git(['-C', repo, 'ls-files', '-co', '--exclude-standard', '-z', '--', ...PATHS]);
  if (status !== 0) throw new Error('git ls-files failed');
  for (const file of new Set(stdout.split('\0').filter(Boolean))) {
    const from = path.join(repo, file);
    if (!fs.existsSync(from)) continue; // deleted in the working tree
    const to = path.join(tree, file);
    fs.mkdirSync(path.dirname(to), { recursive: true });
    fs.copyFileSync(from, to);
  }
  return tree;
}

/** The junction to the real node_modules, and the probe where Vitest, tsc and eslint find it. */
function complete(tree, repo) {
  const app = path.join(tree, APP);
  fs.symlinkSync(path.join(repo, APP, 'node_modules'), path.join(app, 'node_modules'), 'junction');
  fs.mkdirSync(path.dirname(path.join(app, PROBE_IN_TREE)), { recursive: true });
  fs.copyFileSync(PROBE, path.join(app, PROBE_IN_TREE));
  return app;
}

function runProbe(app, scratch, name) {
  const out = path.join(scratch, `out-${name}`);
  // One path for both runs: the execution log holds the hash of a snapshot that names the path of its bundle.
  const temp = path.join(scratch, 'temp');
  fs.mkdirSync(out);
  removeTree(temp);
  fs.mkdirSync(temp);
  const env = { ...process.env, TEMP: temp, TMP: temp, KRATE_DEMO_UNCHANGED_OUT: out };
  return { out, ...run(process.execPath, [VITEST, 'run', PROBE_IN_TREE], { cwd: app, env }) };
}

// ---- comparing --------------------------------------------------------------------------------------------------------

// latin1 is one character per byte, so a comparison of the strings is one of the bytes.
const bytesOf = (text) => Buffer.from(text, 'utf8').toString('latin1');

/** The outputs by name with the rule texts replaced, as `{ text, replaced }`, and what is wrong with the set. */
function readOutputs(out, name) {
  const files = fs.readdirSync(out, { recursive: true, withFileTypes: true }).filter((entry) => entry.isFile())
    .map((entry) => path.relative(out, path.join(entry.parentPath, entry.name)).replaceAll('\\', '/'));
  const wanted = INPUTS.flatMap((input) => OUTPUTS.map((output) => `${input}/${output}`));
  const problems = [
    ...[RULE_TEXTS, ...wanted].filter((file) => !files.includes(file)).map((file) => `${file} is missing (${name})`),
    ...files.filter((file) => file !== RULE_TEXTS && !wanted.includes(file)).map((file) => `${file} is no output of the probe (${name})`),
  ];
  if (!files.includes(RULE_TEXTS)) return { problems, outputs: new Map() };

  const texts = JSON.parse(fs.readFileSync(path.join(out, RULE_TEXTS), 'utf8'));
  if (texts.length !== 2 || texts.some((text) => typeof text !== 'string' || text === '')) {
    throw new Error(`${RULE_TEXTS} (${name}) does not hold two texts`);
  }
  // As a text output has them, and as a JSON output has them.
  const forms = [...new Set(texts.flatMap((text) => [text, JSON.stringify(text).slice(1, -1)]))].map(bytesOf);
  const outputs = new Map(wanted.filter((file) => files.includes(file)).map((file) => {
    let text = fs.readFileSync(path.join(out, file), 'latin1');
    let replaced = 0;
    for (const form of forms) {
      const parts = text.split(form);
      replaced += parts.length - 1;
      text = parts.join(REPLACEMENT);
    }
    return [file, { text, replaced }];
  }));
  return { problems, outputs };
}

/** The first line in which the two differ, with a piece of each from just before the place. */
function difference(base, now) {
  let at = 0;
  while (at < base.length && base[at] === now[at]) at += 1;
  const line = base.slice(0, at).split('\n').length;
  const piece = (text) => JSON.stringify(Buffer.from(text.slice(Math.max(0, at - 40), at + 60), 'latin1').toString('utf8'));
  return `differs in line ${line}\n  base: ${piece(base)}\n  now:  ${piece(now)}`;
}

function compareOutputs(outBase, outNow, say) {
  const base = readOutputs(outBase, 'base');
  const now = readOutputs(outNow, 'now');
  const problems = [...base.problems, ...now.problems];
  let replaced = 0;
  let equal = 0;
  for (const [file, before] of base.outputs) {
    const after = now.outputs.get(file);
    if (after === undefined) continue; // named above
    if (before.text !== after.text) problems.push(`${file} ${difference(before.text, after.text)}`);
    else equal += 1;
    if (after.replaced > 0) say(`${file}: ${plural(after.replaced, 'rule text')} replaced`);
    replaced += after.replaced;
  }
  return { problems, replaced, equal };
}

// ---- the list of test edits -------------------------------------------------------------------------------------------

/** The removed lines by file, for the files that the base has. A binary file counts as NaN, which no row covers. */
function removedLines(repo, base) {
  const { status, stdout } = git(['-C', repo, '-c', 'core.safecrlf=false', 'diff', '--numstat', '-z', '--no-renames',
    '--diff-filter=a', base, '--', TESTS]);
  if (status !== 0) throw new Error(`git diff ${base} failed`);
  const removed = new Map();
  for (const entry of stdout.split('\0').filter(Boolean)) {
    const [, count, file] = /^\S+\t(\S+)\t([^]+)$/.exec(entry);
    if (count !== '0') removed.set(file, Number(count));
  }
  return removed;
}

function testEditProblems({ repo, base }) {
  const lines = fs.readFileSync(path.join(repo, TEST_EDITS), 'utf8').split(/\r?\n/);
  const problems = [];
  const rows = new Map();
  const head = lines.indexOf('| File | Removed lines | Reason |');
  if (head < 0) return { problems: [`${TEST_EDITS} has no table "| File | Removed lines | Reason |"`], rows };
  for (const line of lines.slice(head + 2).filter((text) => text.startsWith('|'))) {
    const row = /^\| ([^|]*[^|\s]) \| (\d+) \| ([^|]*[^|\s]) \|$/.exec(line.trimEnd());
    if (!row) problems.push(`"${line}" is no row "| file | number | reason |"`);
    else if (rows.has(row[1])) problems.push(`${row[1]} has two rows`);
    else rows.set(row[1], Number(row[2]));
  }

  const removed = removedLines(repo, base);
  for (const [file, count] of removed) {
    if (!rows.has(file)) problems.push(`${file}: ${Number.isNaN(count) ? 'a changed binary file' : plural(count, 'removed line')} and no row`);
    else if (rows.get(file) !== count) problems.push(`${file}: the row says ${rows.get(file)}, the diff has ${count}`);
  }
  for (const file of rows.keys()) if (!removed.has(file)) problems.push(`${file}: a row and no removed line`);
  return { problems, rows };
}

// ---- the run ----------------------------------------------------------------------------------------------------------

function preconditions(argv, { repo, systemRoot }) {
  if (argv.length > 0) throw new Error('usage: node specs/krate-demo-phase18/evidence/unchanged-outputs.mjs (no arguments)');
  // Not the tar of the PATH: Git Bash's reads F: as the name of a machine.
  const tar = path.join(systemRoot, 'System32', 'tar.exe');
  for (const file of [tar, PROBE, path.join(repo, TEST_EDITS), ...[VITEST, TSC, ESLINT].map((tool) => path.join(repo, APP, tool))]) {
    if (!fs.existsSync(file)) throw new Error(`${file} is missing`);
  }
  const base = phaseBase18(path.join(repo, EVIDENCE, 'records', 'start.md'));
  if (git(['-C', repo, 'rev-parse', '--quiet', '--verify', `${base}^{commit}`]).status !== 0) throw new Error(`${base} is no commit`);
  return { tar, base };
}

/** The checks of the outputs. Gives the names of those that failed, and what was found when none did. */
function checkOutputs({ repo, scratch, base, tar }, say) {
  fs.mkdirSync(scratch, { recursive: true });
  const apps = {
    base: complete(makeBaseTree({ repo, scratch, base, tar }), repo),
    now: complete(makeNowTree({ repo, scratch }), repo),
  };
  const failed = [];
  const check = (name, result) => {
    if (result.ok) return;
    failed.push(name);
    say(`${name}:\n${result.output}`);
  };
  check('tsc', run(process.execPath, [TSC, '--noEmit', '-p', 'tsconfig.json'], { cwd: apps.now }));
  check('eslint', run(process.execPath, [ESLINT, '--max-warnings', '0', PROBE_IN_TREE], { cwd: apps.now }));
  if (failed.length > 0) return { failed };

  const probes = Object.entries(apps).map(([name, app]) => {
    const probe = runProbe(app, scratch, name);
    check(`probe (${name})`, probe);
    return probe.out;
  });
  if (failed.length > 0) return { failed };

  const { problems, ...found } = compareOutputs(...probes, say);
  for (const problem of problems) say(problem);
  return { failed: problems.length > 0 ? ['outputs'] : [], ...found };
}

export async function main(argv, {
  repo = abs('.'), scratch = `${SCRATCH_18}/unchanged`, systemRoot = process.env.SystemRoot ?? 'C:/Windows', say = console.log,
} = {}) {
  let given;
  try {
    given = preconditions(argv, { repo, systemRoot });
  } catch (err) {
    say(`unchanged-outputs: refused: ${errText(err)}`);
    return 2;
  }

  try {
    const edits = testEditProblems({ repo, base: given.base });
    for (const problem of edits.problems) say(problem);

    removeTree(scratch); // of a run that was interrupted
    let result;
    try {
      result = checkOutputs({ repo, scratch, ...given }, say);
    } finally {
      removeTree(scratch);
    }

    const failed = [...(edits.problems.length > 0 ? ['test edits'] : []), ...result.failed];
    if (failed.length > 0) {
      say(`unchanged-outputs: FAIL ${failed.join(', ')}`);
      return 1;
    }
    say(`unchanged-outputs: PASS against ${given.base.slice(0, 9)}: ${plural(result.equal, 'output')} equal, `
      + `${plural(result.replaced, 'rule text')} replaced, ${plural(edits.rows.size, 'listed test edit')}`);
    return 0;
  } catch (err) {
    say(`unchanged-outputs: FAIL ${errText(err)}`);
    return 1;
  }
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
