// The red run of one plugin (specs/krate-demo-phase27 FR-047, SC-002; tasks.md T087; plan 3.10): on the unfixed code each
// defect id of defects.json shows the red lines that it needs, and no line serves two ids.
//
//   node specs/krate-demo-phase27/evidence/red-run.mjs --plugin <folder below plugins/> [--write]
//
// Build the plugin's test program first. The script runs, each by its name and in a redirected profile
// (runWithProfile of test-profile.mjs):
//   - the probe cases, <Plugin>_EditorWindows*, <Plugin>_EditorWindowsShort and <Plugin>_TwoInstances*, as the program
//     lists them, so a case that was split by close order is found too. They print EditorWindowsReport::text() to stdout
//     (std::cout, never INFO, which wraps the lines);
//   - the cases that defects.json names;
//   - every other case of the plugin with the tag [editor-windows], for information only.
//
// defects.json: a list of { id, plugin, needs, reason?, outcome? }. A need is
//   { "case": "<name>" }         that case fails; or
//   { "kind": ..., "order": ..., "phase": ..., "window": ..., "path": ..., "field": ..., "event": ... }
//                                a finding of the probe has all these values, as text() writes them. A list means "one
//                                of these". `event` also covers a longer event that begins with these words. `path` is
//                                the class of the view, its class and tag ("ArcKnob#104"), or its whole path.
// An id without a need has a `reason`. An id that starts with "X-" is a candidate: when its case passes it is "not a bug".
//
// RED RUN FAIL: a need without its line, a needed case that passed or did not finish, one line for two ids, an id without
// need and reason, no finding of the probe, a probe case that the program does not have, a finding line that cannot be
// read, a changed seed of the update check, or a change below plugins/<p>/src since the phase base that is no one-line
// ...ForTest function, no empty line and no line that is only a // comment. A probe case that crashed is no failure by itself, because unfixed code may crash: what it printed
// counts, and the report names the crash.
//
// --write writes red/<plugin>.txt and, when the run passes, the `outcome` of each X- id. Every run that started the
// program adds a line to records/gates/5.jsonl. Exit 0 = pass, 1 = fail, 2 = nothing started.
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { abs, headCommit, phaseBase, PLUGINS, REPO_ROOT, sha256File } from './lane-common.mjs';
import { runWithProfile } from './test-profile.mjs';

const EVIDENCE = path.dirname(fileURLToPath(import.meta.url));
const PROGRAMS = 'build/windows-x64-release/bin/Release';
const STEP = '5';

// ---- the lines of the probe ---------------------------------------------------------------------------------------------

const QUOTED = String.raw`"((?:[^"\\]|\\.)*)"`;
const FINDING = new RegExp(String.raw`^finding kind=(\S+) order=(\S+) phase=(\S+) window=(\S+) event=${QUOTED} `
  + String.raw`restored=(yes|no) path=${QUOTED} field=(\S+) expected=${QUOTED} found=${QUOTED}$`);

const word = (text) => (text === '-' ? '' : text);
const unquote = (text) => text.replace(/\\(.)/g, (_, c) => ({ n: '\n', r: '\r' })[c] ?? c);

/** The finding of one line of EditorWindowsReport::text(), with the line itself; null when it is not exactly one. */
export function parseFinding(line) {
  const m = FINDING.exec(line);
  if (!m) return null;
  const [, kind, order, phase, window, event, restored, viewPath, field, expected, found] = m;
  return { line, kind, order, phase, window: word(window), event: unquote(event), restored, path: unquote(viewPath),
    field: word(field), expected: unquote(expected), found: unquote(found) };
}

function fitsValue(key, wanted, actual) {
  if (actual === wanted) return true;
  if (key === 'event') return actual.startsWith(`${wanted} `);
  if (key !== 'path') return false;
  const view = actual.slice(actual.lastIndexOf('/') + 1).replace(/^\d+:/, '');
  return view === wanted || view.replace(/#-?\d+$/, '') === wanted;
}

/** Whether a finding has every value of a need. Throws for a key that no finding has. */
export function fits(need, finding) {
  return Object.entries(need).every(([key, wanted]) => {
    if (!Object.hasOwn(finding, key)) throw new Error(`defects.json: a finding has no "${key}"`);
    return [wanted].flat().some((value) => fitsValue(key, value, finding[key]));
  });
}

// ---- the verdict ----------------------------------------------------------------------------------------------------------

/**
 * Holds the ids of one plugin against what ran. `cases`: Map of name -> { state, line }, state 'passed', 'failed' (then
 * with its red line) or 'did not finish: ...'. -> { ids: [{ id, result, lines }], problems }; result is 'red', 'not red',
 * for an X- id also 'not a bug' or 'no answer', or the reason of an id without a need.
 */
export function judge(entries, cases, findings) {
  const problems = [];
  const owners = new Map(); // red line -> the ids it serves
  const ids = entries.map(({ id, needs, reason }) => {
    if (needs.length === 0) {
      if (!reason) problems.push(`${id}: no need and no reason`);
      return { id, result: reason ? `not shown red: ${reason}` : 'not red', lines: [] };
    }
    const lines = new Set();
    const gaps = []; // a need that ran and is not red
    const unknown = [];
    for (const need of needs) {
      if (need.case !== undefined) {
        const { state, line } = cases.get(need.case);
        if (state === 'failed') lines.add(line);
        else (state === 'passed' ? gaps : unknown).push(`${id}: its case ${need.case} ${state}`);
      } else {
        const fitting = findings.filter((finding) => fits(need, finding));
        fitting.forEach((finding) => lines.add(finding.line));
        if (fitting.length === 0) gaps.push(`${id}: no line fits ${JSON.stringify(need)}`);
      }
    }
    for (const line of lines) owners.set(line, [...(owners.get(line) ?? []), id]);

    const candidate = id.startsWith('X-');
    problems.push(...unknown, ...(candidate ? [] : gaps));
    let result = 'red';
    if (unknown.length > 0) result = candidate ? 'no answer' : 'not red';
    else if (gaps.length > 0) result = candidate ? 'not a bug' : 'not red';
    return { id, result, lines: [...lines] };
  });
  for (const [line, serves] of owners) {
    if (serves.length > 1) problems.push(`one line for ${serves.join(' and ')}: ${line}`);
  }
  return { ids, problems };
}

// One function whose name ends in ForTest, with its whole body, and nothing else on the line but a comment.
const TEST_SEAM = /^\s*[^{};=#]*\b\w+ForTest\([^{};]*\)[^{};]*\{(?:[^{}]|\{[^{}]*\})*\}\s*(?:\/\/.*)?$/;

// An added line without code. A backslash at its end would take the next line into the comment.
const NO_CODE = /^\s*(?:\/\/.*[^\\\s]\s*|\/\/\s*)?$/;

/** What is wrong with the change below the plugin's src/: `diff` as `git diff -U0` gives it, `untracked` the new files. */
export function sourceProblems(diff, untracked) {
  const problems = untracked.map((file) => `source changed: ${file} is new`);
  for (const section of diff.split(/^diff --git /m).slice(1)) {
    const lines = section.split(/\r?\n/);
    const file = lines[0].replace(/^.* b\//, '');
    const firstHunk = lines.findIndex((line) => line.startsWith('@@'));
    if (firstHunk < 0) problems.push(`source changed: ${file}, without lines to look at`);
    else {
      problems.push(...lines.slice(firstHunk)
        .filter((line) => line.startsWith('-') || (line.startsWith('+') && !TEST_SEAM.test(line.slice(1)) && !NO_CODE.test(line.slice(1))))
        .map((line) => `source changed: ${file}: ${line}`));
    }
  }
  return problems;
}

/** The text of defects.json: one line per id, so that a change of one id is a change of one line. */
export function formatDefects(entries) {
  // JSON.stringify writes a line break inside a string as \n, so each real one is its own.
  return `[\n${entries.map((entry) => `  ${JSON.stringify(entry, null, 1).replace(/\n\s*/g, ' ')}`).join(',\n')}\n]\n`;
}

// ---- the run ----------------------------------------------------------------------------------------------------------------

function git(...args) {
  const r = spawnSync('git', ['-c', 'core.quotepath=off', ...args],
    { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
  if (r.error || r.status !== 0) throw new Error(`git ${args[0]} failed: ${r.error?.message ?? r.stderr.trim()}`);
  return r.stdout;
}
const untrackedFiles = (...paths) =>
  git('ls-files', '--others', '--exclude-standard', '--', ...paths).split('\n').filter(Boolean);

// The commit, the change below the plugin's src/ since the phase base, and the uncommitted test files with their hashes.
function readTree(plugin) {
  const base = phaseBase();
  const source = `plugins/${plugin}/src`;
  const tests = [`plugins/${plugin}/tests`, 'tests/test_helpers'];
  const changed = git('diff', '--name-only', '--no-renames', '--diff-filter=d', 'HEAD', '--', ...tests).split('\n').filter(Boolean);
  return {
    head: headCommit(),
    base,
    diff: git('diff', '--no-color', '--no-ext-diff', '--no-renames', '--src-prefix=a/', '--dst-prefix=b/', '-U0', base, '--', source),
    untracked: untrackedFiles(source),
    testFiles: [...changed, ...untrackedFiles(...tests)].sort().map((file) => ({ path: file, sha256: sha256File(file) })),
  };
}

// The first failed assertion of Catch2's console output on one line, its file without the folder.
function firstFailure(stdout) {
  const lines = stdout.split('\n');
  const at = lines.findIndex((line) => /\(\d+\): FAILED:|:\d+: FAILED:/.test(line));
  if (at < 0) return 'no assertion shown';
  const end = lines.findIndex((line, i) => i > at && line.trim() === '');
  const [where, ...what] = lines.slice(at, end < 0 ? undefined : end).map((line) => line.trim());
  return `${where.replace(/^.*[\\/]/, '').replace(/ FAILED:/, '')} ${what.join(' ')}`.trim();
}

function caseResult(name, { status, signal }, stdout) {
  if (status === 42) return { state: 'failed', line: `case ${name} failed: ${firstFailure(stdout)}` }; // TestFailureExitCode
  if (status === 0 && /^All tests passed \(\d+ assertions? in 1 test case\)/m.test(stdout)) return { state: 'passed' };
  if (status === 0) return { state: 'did not finish: no assertion ran' };
  if (status === null) return { state: `did not finish: ${signal ?? 'no exit code'}` };
  return { state: `did not finish: exit ${status > 255 ? `0x${status.toString(16).toUpperCase()}` : status}` };
}

function reportText({ plugin, command, program, tree, cases, ids, findings, unmatched, problems, lastLine }) {
  const list = (items, none = '(none)') => (items.length > 0 ? items : [none]).map((item) => `  ${item}`);
  return [
    `Krate Demo Phase 27, red run: ${plugin}`,
    `command: ${command}`,
    `program: ${program}, each case by its name through runWithProfile of test-profile.mjs`,
    `HEAD: ${tree.head}`,
    `phase base: ${tree.base}`,
    '', 'Uncommitted test files, with their SHA-256:', ...list(tree.testFiles.map((file) => `${file.sha256}  ${file.path}`)),
    '', `Change below plugins/${plugin}/src since the phase base:`,
    ...list([...tree.diff.split(/\r?\n/).filter(Boolean), ...tree.untracked.map((file) => `new file: ${file}`)]),
    '', 'Cases:', ...list([...cases].map(([name, { state }]) => `${name}: ${state}`)),
    '', `Findings of the probe: ${findings.length}, of which ${unmatched} fit no id.`,
    '', 'Ids:', ...ids.flatMap(({ id, result, lines }) => [`${id}: ${result}`, ...lines.map((line) => `  ${line}`)]),
    '', 'Problems:', ...list(problems),
    '', lastLine, '',
  ].join('\n');
}

/** The command line; returns the exit code. The tests give their own process, tree, evidence folder and output. */
export function main(argv, { run = runWithProfile, tree: treeOf = readTree, evidence = EVIDENCE, print = console.log } = {}) {
  const write = argv.includes('--write');
  const [option, plugin, ...rest] = argv.filter((arg) => arg !== '--write');
  const known = PLUGINS.find(({ folder }) => folder === plugin);
  if (option !== '--plugin' || !known || rest.length > 0) {
    print(`usage: node specs/krate-demo-phase27/evidence/red-run.mjs --plugin <${PLUGINS.map((p) => p.folder).join('|')}> [--write]`);
    return 2;
  }
  const defectsFile = path.join(evidence, 'defects.json');
  const defects = JSON.parse(fs.readFileSync(defectsFile, 'utf8'));
  const entries = defects.filter((entry) => entry.plugin === plugin);
  if (entries.length === 0) {
    print(`red-run: nothing started: defects.json has no id of ${plugin}`);
    return 2;
  }
  const tree = treeOf(plugin);
  const program = `${PROGRAMS}/${known.target}.exe`;
  const problems = [];
  const start = (...args) => {
    const result = run(abs(program), args, { stdio: 'pipe' });
    if (!result.seedUnchanged) {
      problems.push(`settings: the seeded update_state.json of ${result.changedPlugins.join(', ')} changed during ${args[0]}`);
    }
    return { ...result, stdout: (result.stdout ?? '').toString().replaceAll('\r\n', '\n') };
  };

  const listing = start('[editor-windows]', '--list-tests', '--verbosity', 'quiet');
  if (listing.error) {
    print(`red-run: nothing started: ${program}: ${listing.error.message}`);
    return 2;
  }
  const listed = listing.stdout.split('\n').map((line) => line.trim()).filter((name) => name.startsWith(`${known.prefix}_`)).sort();
  const short = `${known.prefix}_EditorWindowsShort`;
  const full = listed.filter((name) => name.startsWith(`${known.prefix}_EditorWindows`) && name !== short);
  const twoInstances = listed.filter((name) => name.startsWith(`${known.prefix}_TwoInstances`));
  const probes = [...full, ...listed.filter((name) => name === short), ...twoInstances];
  if (full.length === 0) problems.push(`the program has no case ${known.prefix}_EditorWindows`);
  if (!listed.includes(short)) problems.push(`the program has no case ${short}`);
  if (twoInstances.length === 0) problems.push(`the program has no case ${known.prefix}_TwoInstances`);

  const needed = entries.flatMap(({ needs }) => needs.map((need) => need.case).filter(Boolean));
  const cases = new Map();
  const findings = new Map(); // by line: two probe cases may print the same one
  const unreadable = [];
  for (const name of new Set([...probes, ...needed, ...listed])) {
    const result = start(name);
    cases.set(name, caseResult(name, result, result.stdout));
    print(`${name}: ${cases.get(name).state}`);
    if (!probes.includes(name)) continue;
    for (const line of result.stdout.split('\n').filter((text) => /^\s*finding kind=/.test(text))) {
      const finding = parseFinding(line);
      if (finding) findings.set(line, finding);
      else unreadable.push(`a finding line of ${name} cannot be read: ${line.trim()}`);
    }
  }

  const all = [...findings.values()];
  const verdict = judge(entries, cases, all);
  problems.push(...sourceProblems(tree.diff, tree.untracked), ...verdict.problems, ...unreadable);
  if (all.length === 0) problems.push('the probe has no finding');
  const used = new Set(verdict.ids.flatMap(({ lines }) => lines));
  const passed = problems.length === 0;
  const lastLine = passed ? 'RED RUN PASS'
    : `RED RUN FAIL ${problems[0]}${problems.length > 1 ? ` (and ${problems.length - 1} more)` : ''}`;
  const command = ['node specs/krate-demo-phase27/evidence/red-run.mjs', ...argv].join(' ');
  const text = reportText({ plugin, command, program, tree, cases, ids: verdict.ids, findings: all,
    unmatched: all.filter(({ line }) => !used.has(line)).length, problems, lastLine });
  print(text.trimEnd());

  if (write) {
    fs.mkdirSync(path.join(evidence, 'red'), { recursive: true });
    fs.writeFileSync(path.join(evidence, 'red', `${plugin}.txt`), text);
    if (passed) {
      for (const { id, result } of verdict.ids.filter((answer) => answer.id.startsWith('X-'))) {
        defects.find((entry) => entry.id === id).outcome = result;
      }
      fs.writeFileSync(defectsFile, formatDefects(defects));
    }
  }
  const exit = passed ? 0 : 1;
  const records = path.join(evidence, 'records', 'gates');
  fs.mkdirSync(records, { recursive: true });
  fs.appendFileSync(path.join(records, `${STEP}.jsonl`),
    `${JSON.stringify({ step: STEP, head: tree.head, command, exit, lastLine })}\n`);
  return exit;
}

if (import.meta.main) process.exitCode = main(process.argv.slice(2));
