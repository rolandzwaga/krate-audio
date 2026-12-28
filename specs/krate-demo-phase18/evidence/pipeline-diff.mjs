// pipeline-diff.mjs -- compares the three tables of pipeline-diff.md with git, in both directions (specs/krate-demo-phase18
// tasks.md T030, plan 3.9; spec FR-031, SC-014).
//
// CLI: node specs/krate-demo-phase18/evidence/pipeline-diff.mjs [--check]
//
//   Table 1   phase base to the working tree         pipeline source, acceptance scripts   File, Class, ID, Why
//   Table 2   end of Phase 16 to the phase base      the same                              File, Phase, Why
//   Table 3   end of Phase 16 to the working tree    test files                            File, Phases
//
// Each table follows its heading "## Table <n>". An untracked file counts as changed, a deleted one too. A file may have
// more than one row, one per reason. The class is `contract` with R1 or R2, or `exception` with an E or G row of
// exceptions.md. The tests of the acceptance scripts are in no table: the spec's "Terms" have them in neither class.
//
// Without --check it prints the rows that are missing. It never writes the file: the reasons are a person's.
//
// Exit codes: 0 the tables are complete, or without --check; 1 --check found a problem, one line each; 2 usage, no
// pipeline-diff.md for --check, or git refused. Reads files and runs git; writes nothing.
import fs from 'node:fs';
import path from 'node:path';

import { abs, errText, git, isPipeline, isTestFile, phaseBase18 } from './lane-common.mjs';

export { isPipeline, isTestFile } from './lane-common.mjs';

export const END_OF_PHASE_16 = '07cc8ae66d6312c91c8454b95450d9b0dd6fe884';

const USAGE = 'usage: node specs/krate-demo-phase18/evidence/pipeline-diff.mjs [--check]';
const EVIDENCE = 'specs/krate-demo-phase18/evidence';
const SHARED = 'plugins/shared/src/presentation/';

const isAcceptanceScript = (file) => /^specs\/krate-demo-phase16\/evidence\/[^/]+(?<!\.test)\.mjs$/.test(file);
const isSource = (file) => isPipeline(file) || isAcceptanceScript(file);

// ---- git ----------------------------------------------------------------------------------------------------------------

// core.safecrlf=false: no warning about line ends for each changed file.
function gitPaths(root, args) {
  const { status, stdout } = git(['-C', root, '-c', 'core.safecrlf=false', ...args]);
  if (status !== 0) throw new Error(`git ${args.join(' ')} ended with ${status}`);
  return stdout.split('\0').filter((file) => file !== '');
}

/** The files that differ between a commit and another one, or the working tree when `to` is not given. */
function changedFiles(root, from, to) {
  const files = gitPaths(root, ['diff', '--name-only', '--no-renames', '-z', from, ...(to === undefined ? [] : [to]), '--']);
  return to === undefined ? [...files, ...gitPaths(root, ['ls-files', '--others', '--exclude-standard', '-z'])] : files;
}

// ---- the tables ---------------------------------------------------------------------------------------------------------

const cellsOf = (line) => line.trim().replace(/^\||\|$/g, '').split('|').map((cell) => cell.trim());
const rowOf = (cells) => `| ${cells.join(' | ')} |`;

/** The rows below each heading "## Table <n>" of the text, without the head: { headings, rows }, both by n. */
function readTables(text) {
  const tables = Object.fromEntries([1, 2, 3].map((n) => [n, { headings: 0, rows: [] }]));
  let table;
  for (const line of text.split(/\r?\n/)) {
    if (/^#{1,2} /.test(line)) {
      table = tables[/^## Table ([123])\b/.exec(line)?.[1]];
      if (table) ++table.headings;
    } else if (table && line.startsWith('|')) {
      const [file, ...rest] = cellsOf(line);
      if (file !== 'File' && !/^:?-+:?$/.test(file)) table.rows.push([file.replace(/^`(.*)`$/, '$1'), ...rest]);
    }
  }
  return tables;
}

function classProblem([, name, id], exceptionIds) {
  const known = { contract: ['R1', 'R2'], exception: exceptionIds };
  if (!Object.hasOwn(known, name)) return `unknown class "${name}"`;
  return known[name].includes(id) ? null : `unknown ID "${id}" for the class ${name}`;
}

function rowProblem(n, row, head, exceptionIds) {
  if (row.length !== head.length) return `the row has ${row.length} cells, not ${head.length}`;
  const empty = row.indexOf('');
  if (empty >= 0) return `"${head[empty]}" is empty`;
  return n === 1 ? classProblem(row, exceptionIds) : null;
}

// ---- the shared presentation files --------------------------------------------------------------------------------------

/** A file that names a folder of plugins/ but `shared`, by the rule of tools/lint-demo-plugin-names.js. */
function pluginNameProblems(root) {
  const plugins = fs.readdirSync(path.join(root, 'plugins'), { withFileTypes: true })
    .filter((entry) => entry.isDirectory() && entry.name !== 'shared').map((entry) => entry.name.toLowerCase());
  const files = gitPaths(root, ['ls-files', '--cached', '--others', '--exclude-standard', '-z', '--', SHARED])
    .filter((file) => fs.existsSync(path.join(root, file)));
  return files.flatMap((file) => {
    const text = `${file.slice(SHARED.length)}\n${fs.readFileSync(path.join(root, file), 'utf8')}`.toLowerCase();
    return plugins.filter((name) => text.includes(name)).map((name) => `${file}: names the plugin ${name}`);
  });
}

// ---- the command --------------------------------------------------------------------------------------------------------

function compare({ root, base, end16, needsFile }) {
  const tablesFile = path.join(root, EVIDENCE, 'pipeline-diff.md');
  if (needsFile && !fs.existsSync(tablesFile)) throw new Error(`${EVIDENCE}/pipeline-diff.md is missing`);
  const tables = readTables(fs.existsSync(tablesFile) ? fs.readFileSync(tablesFile, 'utf8') : '');
  const exceptionIds = fs.readFileSync(path.join(root, EVIDENCE, 'exceptions.md'), 'utf8').split(/\r?\n/)
    .filter((line) => line.startsWith('|')).map((line) => cellsOf(line)[0]).filter((id) => /^[EG]\d+$/.test(id));

  const ranges = [
    { n: 1, head: ['File', 'Class', 'ID', 'Why'], changed: changedFiles(root, base).filter(isSource) },
    { n: 2, head: ['File', 'Phase', 'Why'], changed: changedFiles(root, end16, base).filter(isSource) },
    { n: 3, head: ['File', 'Phases'], changed: changedFiles(root, end16).filter(isTestFile) },
  ];
  const problems = [];
  const missing = [];
  for (const { n, head, changed } of ranges) {
    const { headings, rows } = tables[n];
    const say = (what) => problems.push(`Table ${n}: ${what}`);
    if (headings !== 1) say(`${headings} headings "## Table ${n}", there must be one`);
    const listed = new Set(rows.map(([file]) => file));
    const files = [...new Set(changed)].filter((file) => !listed.has(file)).sort();
    for (const file of files) say(`${file} changed and is not listed`);
    missing.push({ n, head, files });
    for (const row of rows) {
      if (!changed.includes(row[0])) say(`${row[0]} is listed and has no change that belongs here`);
      const problem = rowProblem(n, row, head, exceptionIds);
      if (problem !== null) say(`${row[0]}: ${problem}`);
    }
  }
  return { problems: [...problems, ...pluginNameProblems(root)], missing };
}

/** Runs the command and returns the exit code. The seams are for the tests. */
export function main(argv, { root = abs('.'), base, end16 = END_OF_PHASE_16, say = console.log } = {}) {
  const check = argv[0] === '--check';
  if (argv.length > (check ? 1 : 0)) {
    say(USAGE);
    return 2;
  }
  let result;
  try {
    result = compare({ root, base: base ?? phaseBase18(), end16, needsFile: check });
  } catch (err) {
    say(`PIPELINE DIFF NOT STARTED: ${errText(err)}`);
    return 2;
  }
  const { problems, missing } = result;
  if (check) {
    for (const problem of problems) say(problem);
    say(problems.length > 0 ? `PIPELINE DIFF FAILED: ${problems.length} problem(s)` : 'PIPELINE DIFF PASSED: the three tables agree with git');
    return problems.length > 0 ? 1 : 0;
  }
  let count = 0;
  for (const { n, head, files } of missing.filter((table) => table.files.length > 0)) {
    say(`## Table ${n}\n\n${[head, head.map(() => '---'), ...files.map((file) => [file, ...head.slice(1).map(() => '')])].map(rowOf).join('\n')}\n`);
    count += files.length;
  }
  say(`${count} row(s) are missing`);
  return 0;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
