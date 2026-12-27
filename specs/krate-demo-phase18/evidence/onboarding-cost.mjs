// onboarding-cost.mjs -- the line counts of onboarding.md: what the second plugin has cost (specs/krate-demo-phase18 tasks.md
// T031, plan 3.9; spec FR-032, SC-014). A report: no number is a bar, and nothing decides by one. Reads files and starts git.
//
// CLI: node specs/krate-demo-phase18/evidence/onboarding-cost.mjs [--check]
//   (no option)  prints the table between its two markers, to be put into onboarding.md; writes nothing
//   --check      compares the table between the markers of onboarding.md with the counts of now
//
// A line is a newline-terminated line. A changed file counts with its added and removed lines since the phase base, a new
// one in full, committed or not.
//
// Exit codes: 0 printed, or the table is equal; 1 it differs; 2 usage, or something to count or to compare is missing.
import fs from 'node:fs';
import path from 'node:path';

import { abs, errText, git, isPipeline, isTestFile, phaseBase18, readAcceptanceData } from './lane-common.mjs';

const NAME = 'onboarding-cost';
const USAGE = `usage: node specs/krate-demo-phase18/evidence/${NAME}.mjs [--check]`;
const FILE = path.join(import.meta.dirname, 'onboarding.md');
const DATA_FILE = 'specs/krate-demo-phase18/evidence/acceptance-seraphis.json';
export const BEGIN = '<!-- onboarding-cost:begin -->';
export const END = '<!-- onboarding-cost:end -->';

// The lane scripts and rule modules of the spec's "Terms"; their tests are tests.
const ACCEPTANCE_SCRIPT = /^specs\/krate-demo-phase16\/evidence\/[^/]+\.mjs$/;
const isAcceptanceTest = (file) => ACCEPTANCE_SCRIPT.test(file) && file.endsWith('.test.mjs');

// ---- counting ---------------------------------------------------------------------------------------------------------

/** The newline-terminated lines of a file's bytes; 0 for a binary file, by git's own rule (a NUL in the first 8000 bytes). */
export function lineCount(bytes) {
  if (bytes.subarray(0, 8000).includes(0)) return 0;
  let count = 0;
  for (let at = bytes.indexOf(10); at !== -1; at = bytes.indexOf(10, at + 1)) count += 1;
  return count;
}

/** The lines of C++ text that only a build with the Presentation API has, with the directives around them. */
export function guardedLines(text) {
  let count = 0;
  let depth = 0; // of #if, from the guard on
  let built = false;
  for (const line of text.split('\n')) {
    const directive = /^\s*#\s*(if|else|elif|endif)/.exec(line)?.[1];
    if (depth === 0) {
      if (!/^\s*#\s*if\s+KRATE_PRESENTATION_API\b/.test(line)) continue;
      depth = 1;
      built = true;
      count += 1;
      continue;
    }
    const ofTheGuard = depth === 1 && directive !== undefined && directive !== 'if';
    if (ofTheGuard) built = false;
    if (built || ofTheGuard) count += 1;
    if (directive === 'if') depth += 1;
    if (directive === 'endif') depth -= 1;
  }
  return count;
}

const sum = (numbers) => numbers.reduce((total, n) => total + n, 0);

/**
 * The rows of the table: { id, part, files, lines, how }. `repo` is the repository's folder, `dataFile` the acceptance data
 * file below it. Throws when a file that the data names is missing or git gives no answer.
 */
export function countCost({ repo = abs('.'), base = phaseBase18(), dataFile = DATA_FILE } = {}) {
  const at = (file) => path.resolve(repo, file);
  const read = (file) => fs.readFileSync(at(file));
  const linesOf = (file) => lineCount(read(file));
  const list = (...args) => { // what git prints with -z
    const { status, stdout } = git(['-C', repo, '-c', 'core.safecrlf=false', ...args]);
    if (status !== 0) throw new Error(`git ${args.join(' ')} failed with exit code ${status}`);
    return stdout.split('\0').filter((entry) => entry !== '');
  };
  const filesBelow = (folder) => list('ls-files', '-z', '--cached', '--others', '--exclude-standard', '--', folder)
    .filter((file) => fs.existsSync(at(file)));

  const { plugin, sidecar, runConfiguration } = readAcceptanceData(at(dataFile), { needsTrial: false });

  const changes = [
    ...list('diff', '--numstat', '--no-renames', '-z', base).map((entry) => {
      const [added, removed, file] = entry.split('\t'); // "-" and "-" for a binary file
      return { file, added: Number(added) || 0, removed: Number(removed) || 0 };
    }),
    ...list('ls-files', '-z', '--others', '--exclude-standard').map((file) => ({ file, added: null, removed: 0 })),
  ];

  const wholeFiles = (id, part, files, how) => ({ id, part, files: files.length, lines: sum(files.map(linesOf)), how });
  const changedFiles = (id, part, belongs) => {
    const files = changes.filter(({ file }) => belongs(file));
    const added = sum(files.map((change) => change.added ?? linesOf(change.file)));
    const removed = sum(files.map((change) => change.removed));
    return { id, part, files: files.length, lines: added + removed, how: `changed since \`${base.slice(0, 9)}\`: ${added} added, ${removed} removed` };
  };
  const names = (files) => files.map((file) => `\`${file}\``).join(', ');

  const configuration = [runConfiguration, path.posix.join(path.posix.dirname(runConfiguration), 'lane-data.json'), dataFile];
  const examples = `apps/krate-demo/authoring/examples/${plugin}/`;
  const source = `plugins/${plugin}/src/`;
  const presentation = filesBelow(source)
    .map((file) => (path.posix.basename(file).startsWith('presentation') ? linesOf(file) : guardedLines(read(file).toString('utf8'))))
    .filter((count) => count > 0);

  return [
    wholeFiles('sidecar', 'Sidecar', [sidecar], names([sidecar])),
    wholeFiles('configuration', 'Configuration files, without the manual', configuration, names(configuration)),
    wholeFiles('examples', 'Examples', filesBelow(examples), `all of ${names([examples])}`),
    changedFiles('pipeline', 'Pipeline source and acceptance scripts',
      (file) => isPipeline(file) || (ACCEPTANCE_SCRIPT.test(file) && !isAcceptanceTest(file))),
    changedFiles('tests', 'Tests of both, with their fixtures',
      (file) => (isTestFile(file) && !file.startsWith(examples)) || isAcceptanceTest(file)),
    {
      id: 'presentation', part: 'Beside them: the plugin\'s presentation code, from earlier phases', files: presentation.length, lines: sum(presentation),
      how: `below ${names([source])}: the files \`presentation*\`, and the \`KRATE_PRESENTATION_API\` blocks of the others`,
    },
  ];
}

// ---- the table --------------------------------------------------------------------------------------------------------

const tableOf = (rows) => ['| Part | Files | Lines | What is counted |', '|---|---:|---:|---|',
  ...rows.map(({ part, files, lines, how }) => `| ${part} | ${files} | ${lines} | ${how} |`)];

/** What is wrong with the table between the markers of `text`; [] when it is `table`. */
function tableProblems(text, table) {
  const parts = text.split(BEGIN);
  const inside = parts.length === 2 ? parts[1].split(END) : [];
  if (inside.length !== 2) return [`there must be one ${BEGIN} and one ${END} after it`];
  const found = inside[0].split(/\r?\n/).map((line) => line.trim()).filter((line) => line !== '');
  if (found.join('\n') === table.join('\n')) return [];
  return [
    ...found.filter((line) => !table.includes(line)).map((line) => `in the file, not counted now: ${line}`),
    ...table.filter((line) => !found.includes(line)).map((line) => `counted now, not in the file: ${line}`),
    'the table differs from the counts of now',
  ];
}

/** The command; gives the exit code. The seams are for the tests. */
export function main(argv, { file = FILE, say = console.log, ...where } = {}) {
  let table;
  let text;
  const check = argv[0] === '--check';
  try {
    if (argv.length > (check ? 1 : 0)) throw new Error(USAGE);
    if (check) text = fs.readFileSync(file, 'utf8');
    table = tableOf(countCost(where));
  } catch (err) {
    say(`${NAME}: refused: ${errText(err)}`);
    return 2;
  }
  if (!check) {
    for (const line of [BEGIN, '', ...table, '', END]) say(line);
    say(`${NAME}: printed, nothing written`);
    return 0;
  }
  const problems = tableProblems(text, table);
  for (const problem of problems) say(problem);
  say(problems.length === 0 ? `${NAME}: PASS the table is what is counted now` : `${NAME}: FAIL ${path.basename(file)}: print the table again`);
  return problems.length === 0 ? 0 : 1;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
