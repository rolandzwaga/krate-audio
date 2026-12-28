// Tests for pipeline-diff.mjs (specs/krate-demo-phase18 tasks.md T030; plan 3.9; spec FR-031, SC-014).
// Run: node --test specs/krate-demo-phase18/evidence/pipeline-diff.test.mjs
// Every rule runs on a small git repository planted in an fs.mkdtemp folder. Starts git only.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import * as common from './lane-common.mjs';
import { END_OF_PHASE_16, isPipeline, isTestFile, main } from './pipeline-diff.mjs';

const HOST = 'apps/krate-demo/host/CMakeLists.txt';
const LOCK = 'apps/krate-demo/contracts/package-lock.json';
const LINT = 'tools/lint-demo-a.js';
const HELPER = 'plugins/shared/src/presentation/helper/any.h';
const ACCEPTANCE = 'specs/krate-demo-phase16/evidence/rules.mjs';
const BOTH = 'apps/krate-demo/src/both.ts'; // changed in both ranges
const EARLIER = 'apps/krate-demo/src/earlier.ts'; // changed before the phase base only
const GONE = 'apps/krate-demo/src/gone.ts'; // deleted in the working tree
const UNTRACKED = 'apps/krate-demo/src/neu ü.ts';
const SAME = 'apps/krate-demo/src/same.ts'; // never changed
const TEST_EARLIER = 'apps/krate-demo/tests/unit/earlier.test.ts';
const TEST_NOW = 'apps/krate-demo/host/tests/now_test.cpp';
const TEST_UNTRACKED = 'apps/krate-demo/authoring/examples/alpha/new.json';
// Changed, and in no table.
const OUTSIDE = [
  'plugins/alpha/src/a.cpp', 'specs/krate-demo-phase16/evidence/rules.test.mjs', 'specs/krate-demo-phase16/evidence/records/a.mjs',
  'tools/run-gate.js',
];

const NOW = [HOST, LOCK, LINT, HELPER, ACCEPTANCE, BOTH, GONE];
const TABLES_FILE = 'specs/krate-demo-phase18/evidence/pipeline-diff.md';
const EXCEPTIONS_FILE = 'specs/krate-demo-phase18/evidence/exceptions.md';

// What a complete pipeline-diff.md of the planted repository lists: table to [file, ...the other cells].
const complete = () => ({
  1: [...NOW, UNTRACKED].map((file) => [file, 'contract', 'R1', 'a reason']),
  2: [BOTH, EARLIER].map((file) => [file, '17', 'a reason']),
  3: [[TEST_EARLIER, '17'], [TEST_NOW, '18'], [TEST_UNTRACKED, '18']],
});
const HEADS = { 1: ['File', 'Class', 'ID', 'Why'], 2: ['File', 'Phase', 'Why'], 3: ['File', 'Phases'] };
const row = (...cells) => `| ${cells.join(' | ')} |`;
const tableOf = (head, rows) => [row(...head), row(...head.map(() => '---')), ...rows.map((cells) => row(...cells))].join('\n');
const documentOf = (tables) => ['# Pipeline diff\n', ...Object.entries(tables)
  .map(([n, rows]) => `## Table ${n}: a title\n\nA sentence.\n\n${tableOf(HEADS[n], rows)}\n`)].join('\n');

const EXCEPTIONS = `# Exceptions

E7 is only spoken of.

## List 1

${tableOf(['ID', 'What'], [['E1', 'a'], ['R1', 'b']])}

## List 2

${tableOf(['ID', 'What'], [['G1', 'c']])}
`;

function planted(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p18-diff-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  const write = (file, text) => {
    const at = path.join(root, file);
    fs.mkdirSync(path.dirname(at), { recursive: true });
    fs.writeFileSync(at, text);
  };
  const git = (...args) => {
    const { status, stdout } = common.git(['-C', root, '-c', 'core.autocrlf=false', '-c', 'commit.gpgsign=false', '-c', 'user.name=t',
      '-c', 'user.email=t@example.invalid', ...args]);
    assert.equal(status, 0, `git ${args.join(' ')}`);
    return stdout.trim();
  };
  const commit = () => {
    git('add', '-A');
    git('commit', '-q', '-m', 'planted');
    return git('rev-parse', 'HEAD');
  };

  git('init', '-q');
  write('.gitignore', 'node_modules/\n');
  write(EXCEPTIONS_FILE, EXCEPTIONS);
  for (const file of [...NOW, EARLIER, SAME, TEST_EARLIER, TEST_NOW, ...OUTSIDE]) write(file, 'one\n');
  const end16 = commit();
  for (const file of [BOTH, EARLIER, TEST_EARLIER]) write(file, 'two\n');
  const base = commit();
  for (const file of [...NOW, TEST_NOW, ...OUTSIDE]) write(file, 'three\n');
  fs.rmSync(path.join(root, GONE));
  for (const file of [UNTRACKED, TEST_UNTRACKED, 'apps/krate-demo/node_modules/a/index.js']) write(file, 'new\n');

  const run = (argv, commits = {}) => {
    const lines = [];
    const code = main(argv, { root, base, end16, say: (text) => lines.push(...text.split('\n')), ...commits });
    return { code, lines };
  };
  const check = (tables) => {
    write(TABLES_FILE, documentOf(tables));
    return run(['--check']);
  };
  return { root, write, git, commit, run, check };
}

/** --check failed with this one problem; the last line is the verdict. */
function oneProblem({ code, lines }, ...parts) {
  assert.equal(code, 1, lines.join('\n'));
  assert.equal(lines.length, 2, lines.join('\n'));
  for (const part of parts) assert.ok(lines[0].includes(part), `"${lines[0]}" does not say ${part}`);
  assert.match(lines[1], /^PIPELINE DIFF FAILED: 1 problem/);
}

test('--check: a complete file passes', (t) => {
  const { code, lines } = planted(t).check(complete());
  assert.equal(code, 0, lines.join('\n'));
  assert.equal(lines.length, 1);
  assert.match(lines[0], /^PIPELINE DIFF PASSED/);
});

test('--check names each changed file that its table does not list', (t) => {
  const { check } = planted(t);
  let cases = 0;
  for (const [n, rows] of Object.entries(complete())) {
    for (const [file] of rows) {
      const tables = complete();
      tables[n] = rows.filter((cells) => cells[0] !== file);
      oneProblem(check(tables), `Table ${n}`, file, 'not listed');
      ++cases;
    }
  }
  assert.equal(cases, 13);
});

test('--check names a listed file without a change', (t) => {
  const { check } = planted(t);
  const withRow = (n, ...cells) => {
    const tables = complete();
    tables[n].push(cells);
    return check(tables);
  };
  // EARLIER did not change since the phase base, a test file belongs to table 3 only, and OUTSIDE is no pipeline file.
  for (const file of [SAME, EARLIER, TEST_NOW, ...OUTSIDE, 'apps/krate-demo/src/never-there.ts']) {
    oneProblem(withRow(1, file, 'contract', 'R1', 'a reason'), 'Table 1', file, 'no change');
  }
  oneProblem(withRow(2, HOST, '17', 'a reason'), 'Table 2', HOST, 'no change');
  oneProblem(withRow(3, BOTH, '18'), 'Table 3', BOTH, 'no change');
});

test('--check: the class and the ID of table 1', (t) => {
  const { check } = planted(t);
  const withRow = (...cells) => {
    const tables = complete();
    tables[1][0] = [HOST, ...cells, 'a reason'];
    return check(tables);
  };
  for (const cells of [['contract', 'R1'], ['contract', 'R2'], ['exception', 'E1'], ['exception', 'G1']]) {
    assert.equal(withRow(...cells).code, 0, cells.join(' '));
  }
  for (const name of ['special', 'Contract', 'contract or exception']) {
    oneProblem(withRow(name, 'R1'), 'Table 1', HOST, `class "${name}"`);
  }
  // E7 stands in a sentence of exceptions.md and in no row.
  for (const [name, id] of [['contract', 'R3'], ['contract', 'E1'], ['exception', 'R1'], ['exception', 'E2'], ['exception', 'E7'],
    ['exception', 'G2'], ['exception', 'ID']]) {
    oneProblem(withRow(name, id), 'Table 1', HOST, `ID "${id}"`);
  }
});

test('--check: an empty cell, a cell too few, and a table that is not there', (t) => {
  const { check } = planted(t);
  const withRow = (n, ...cells) => {
    const tables = complete();
    tables[n][0] = cells;
    return check(tables);
  };
  oneProblem(withRow(1, HOST, 'contract', 'R1', ''), 'Table 1', HOST, '"Why" is empty');
  oneProblem(withRow(2, BOTH, '', 'a reason'), 'Table 2', BOTH, '"Phase" is empty');
  oneProblem(withRow(3, TEST_EARLIER, ''), 'Table 3', TEST_EARLIER, '"Phases" is empty');
  oneProblem(withRow(2, BOTH, '17'), 'Table 2', BOTH, '2 cells');

  const { 1: first, 3: third } = complete();
  const { code, lines } = check({ 1: first, 3: third });
  assert.equal(code, 1);
  assert.ok(lines.some((text) => text.includes('0 headings "## Table 2"')), lines.join('\n'));
});

test('--check: a file in backticks and a file with two reasons are fine', (t) => {
  const tables = complete();
  tables[1] = tables[1].map(([file, ...rest]) => [`\`${file}\``, ...rest]);
  tables[1].push([HOST, 'exception', 'G1', 'another reason']);
  const { code, lines } = planted(t).check(tables);
  assert.equal(code, 0, lines.join('\n'));
});

test('--check names a shared presentation file that names a plugin', (t) => {
  const { write, commit, run, check } = planted(t);
  write(HELPER, 'three\n// as ALPHA does it\n');
  oneProblem(check(complete()), HELPER, 'names the plugin alpha');
  write(HELPER, 'three\n// plugins/shared\n'); // `shared` is no plugin
  assert.equal(check(complete()).code, 0);

  // Also a file that did not change in any range.
  write(HELPER, 'const char* kFor = "alpha";\n');
  const head = commit();
  const { code, lines } = run(['--check'], { base: head, end16: head });
  assert.equal(code, 1);
  assert.ok(lines.some((text) => text.includes(HELPER) && text.includes('names the plugin alpha')), lines.join('\n'));
});

test('without --check: the missing rows, and nothing is written', (t) => {
  const { root, write, git, run } = planted(t);
  const isRow = (text) => text.startsWith('| ') && !text.startsWith('| File') && !text.startsWith('| ---');
  const headings = (lines) => lines.filter((text) => text.startsWith('## '));
  const status = git('status', '--porcelain');

  // Before the file is there: every row, below the heading of its table.
  const all = run([]);
  assert.equal(all.code, 0);
  assert.equal(git('status', '--porcelain'), status);
  assert.equal(fs.existsSync(path.join(root, TABLES_FILE)), false);
  assert.deepEqual(headings(all.lines), ['## Table 1', '## Table 2', '## Table 3']);
  const expected = Object.values(complete()).flat().map(([file, ...rest]) => row(file, ...rest.map(() => '')));
  assert.deepEqual(all.lines.filter(isRow).sort(), expected.sort());

  // What it prints, with the cells filled in, is a file that passes.
  const cells = { '## Table 1': ['contract', 'R1', 'a reason'], '## Table 2': ['17', 'a reason'], '## Table 3': ['18'] };
  let heading;
  const filled = all.lines.map((text) => {
    if (text.startsWith('## ')) heading = text;
    return isRow(text) ? row(text.split('|')[1].trim(), ...cells[heading]) : text;
  });
  write(TABLES_FILE, filled.join('\n'));
  assert.equal(run(['--check']).code, 0);

  // One row is missing: that one only, and the file stays as it is.
  const tables = complete();
  tables[1] = tables[1].filter(([file]) => file !== LOCK);
  write(TABLES_FILE, documentOf(tables));
  const one = run([]);
  assert.equal(one.code, 0);
  assert.deepEqual(headings(one.lines), ['## Table 1']);
  assert.deepEqual(one.lines.filter(isRow), [row(LOCK, '', '', '')]);
  assert.equal(fs.readFileSync(path.join(root, TABLES_FILE), 'utf8'), documentOf(tables));
});

test('exit 2: a wrong argument, --check without the file, an unknown commit', (t) => {
  const { run } = planted(t);
  const refused = (result, pattern) => {
    assert.equal(result.code, 2);
    assert.match(result.lines.join('\n'), pattern);
  };
  refused(run(['--write']), /usage: node specs\/krate-demo-phase18\/evidence\/pipeline-diff\.mjs/);
  refused(run(['a.md']), /usage:/);
  refused(run(['--check']), /pipeline-diff\.md/);
  refused(run([], { base: 'd'.repeat(40) }), /d{40}/);
});

test('the end of Phase 16 is the spec\'s commit, and the two classes of files are passed on', () => {
  const spec = fs.readFileSync(path.join(import.meta.dirname, '..', 'spec.md'), 'utf8');
  assert.match(END_OF_PHASE_16, /^[0-9a-f]{40}$/);
  assert.ok(spec.includes(`**End of Phase 16:** commit \`${END_OF_PHASE_16}\``));
  assert.equal(isPipeline, common.isPipeline);
  assert.equal(isTestFile, common.isTestFile);
});
