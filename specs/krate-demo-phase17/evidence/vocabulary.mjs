// What the conformance probe used, as a record (specs/krate-demo-phase17 tasks.md T044): SC-012.
// Run: node specs/krate-demo-phase17/evidence/vocabulary.mjs <gate output> <gate output> [--out <file>]
//
// Each <gate output> is the saved output of one closing gate. Its last line, as tools/run-gate.js prints it, names the
// log folder; the shard logs there hold one line per implementation:
//   PRESENTATION-CONFORMANCE {"plugin":"…","groups":[…],"checks":{…},"types":{…},"actions":{…},"findings":0}
// `types` and `actions` give a count per name. The names are the contract's, read from its header.
//
// Exit codes:
//   0  the record is written (default records/vocabulary.json): HEAD, and the types and actions of each implementation
//   1  a gate is not green or its logs are gone; a line is missing, there twice or unreadable; findings; the fixture
//      lacks a type or an action. No record is written
//   2  nothing judged: a wrong argument, or a gate output, the contract or HEAD cannot be read
import fs from 'node:fs';
import path from 'node:path';
import { parseArgs } from 'node:util';

import { abs, headCommit, RECORDS_DIR, writeJson } from './lane-common.mjs';

export const DEFAULT_RECORD = `${RECORDS_DIR}/vocabulary.json`;
const CONTRACT = 'plugins/shared/src/presentation/presentation_contract.h';
const MARK = 'PRESENTATION-CONFORMANCE';
const IMPLEMENTATIONS = ['profundum', 'seraphis', 'fixture'];
const COMPLETE = 'fixture'; // the implementation that has to use every word (DS6)

const linesOf = (text) => text.split(/\r?\n/);

/** The wire names of the element types and the actions, from the text of the contract header: { types, actions }. */
export function contractWords(header = fs.readFileSync(abs(CONTRACT), 'utf8')) {
  const namesOf = (enumName) => {
    const table = new RegExp(`struct WireNameTable<${enumName}> \\{[^{}]*std::array<std::string_view, (\\d+)> kNames\\{([^{}]*)\\}`)
      .exec(header);
    const names = table ? [...table[2].matchAll(/"([^"]+)"/g)].map((m) => m[1]) : [];
    if (names.length === 0 || names.length !== Number(table[1])) throw new Error(`${CONTRACT}: no readable name table of ${enumName}`);
    return names;
  };
  return { types: namesOf('ElementType'), actions: namesOf('ActionType') };
}

// One gate: { output, lastLine, logs, printed: [{ log, json }] }, `json` being the text after the mark. Adds to `problems`.
function readGate(output, text, problems) {
  const lastLine = linesOf(text).filter((line) => line.trim() !== '').at(-1)?.trim() ?? '(empty)';
  const gate = { output, lastLine, logs: null, printed: [] };
  if (!/^GATE GREEN\b/.test(lastLine)) {
    problems.push(`${output}: the last line is not GATE GREEN: ${lastLine}`);
    return gate;
  }
  gate.logs = / logs=(.+)$/.exec(lastLine)?.[1] ?? null;
  if (gate.logs === null) {
    problems.push(`${output}: the last line names no log folder: ${lastLine}`);
    return gate;
  }
  try {
    for (const name of fs.readdirSync(gate.logs).filter((file) => file.endsWith('.log')).sort()) {
      const log = path.join(gate.logs, name);
      for (const line of linesOf(fs.readFileSync(log, 'utf8'))) {
        if (line.startsWith(MARK)) gate.printed.push({ log, json: line.slice(MARK.length) });
      }
    }
  } catch (error) {
    problems.push(`${output}: cannot read the log folder: ${error.message}`);
  }
  return gate;
}

const isObject = (value) => typeof value === 'object' && value !== null && !Array.isArray(value);

function parseObject(json) {
  try {
    const value = JSON.parse(json);
    return isObject(value) ? value : null;
  } catch {
    return null;
  }
}

// The words of `known` that `used` counts at least once, with their counts, in the contract's order.
function usedWords(plugin, key, used, known, problems) {
  if (!isObject(used) || !Object.values(used).every((n) => Number.isInteger(n) && n >= 0)) {
    problems.push(`${plugin}: ${key} is no list of counts`);
    return {};
  }
  for (const name of Object.keys(used).filter((word) => !known.includes(word))) {
    problems.push(`${plugin}: ${key} names "${name}", which the contract does not have`);
  }
  if (plugin === COMPLETE) {
    for (const name of known.filter((word) => !used[word])) problems.push(`${plugin}: ${key} without ${name}`);
  }
  return Object.fromEntries(known.filter((word) => used[word]).map((word) => [word, used[word]]));
}

// The types and actions of each implementation, from the printed lines of both gates. Adds to `problems`.
function judgeLines(printed, words, problems) {
  const reports = [];
  for (const { log, json } of printed) {
    const report = parseObject(json);
    if (report === null) problems.push(`${log}: the text after ${MARK} is not a JSON object`);
    else if (!IMPLEMENTATIONS.includes(report.plugin)) problems.push(`${log}: unknown implementation ${JSON.stringify(report.plugin)}`);
    else reports.push(report);
  }
  const implementations = {};
  for (const plugin of IMPLEMENTATIONS) {
    const own = reports.filter((report) => report.plugin === plugin);
    if (own.length !== 1) {
      problems.push(own.length === 0 ? `${plugin}: no ${MARK} line` : `${plugin}: ${own.length} ${MARK} lines, exactly one is allowed`);
      continue;
    }
    const [{ types, actions, findings }] = own;
    if (findings !== 0) problems.push(`${plugin}: findings is ${JSON.stringify(findings)}, required is 0`);
    implementations[plugin] = {
      types: usedWords(plugin, 'types', types, words.types, problems),
      actions: usedWords(plugin, 'actions', actions, words.actions, problems),
    };
  }
  return implementations;
}

/** Judges, prints and writes the record; returns the exit code. The options are for the tests. */
export function run(argv, { head = headCommit, words = contractWords, write = (part) => process.stdout.write(part) } = {}) {
  let input;
  try {
    const { values, positionals } = parseArgs({ args: argv, options: { out: { type: 'string' } }, allowPositionals: true });
    if (positionals.length !== 2) throw new Error(`${positionals.length} gate output(s) named, required are 2`);
    input = {
      out: values.out === undefined ? abs(DEFAULT_RECORD) : path.resolve(values.out),
      outputs: positionals.map((file) => ({ file, text: fs.readFileSync(file, 'utf8') })),
      words: words(),
      head: head(),
    };
  } catch (error) {
    write(`VOCABULARY NOT STARTED: ${error.message}\nusage: vocabulary.mjs <gate output> <gate output> [--out <file>]\n`);
    return 2;
  }

  const problems = [];
  const gates = input.outputs.map(({ file, text }) => readGate(file, text, problems));
  // Without the logs of both gates, every line of the unread one would be reported as missing.
  const implementations = problems.length === 0 ? judgeLines(gates.flatMap((gate) => gate.printed), input.words, problems) : {};
  for (const problem of problems) write(`${problem}\n`);
  if (problems.length > 0) {
    write(`VOCABULARY FAILED: ${problems.length} problem(s), no record written\n`);
    return 1;
  }
  writeJson(input.out, {
    head: input.head,
    gates: gates.map(({ output, logs, lastLine }) => ({ output, logs, lastLine })),
    implementations,
  });
  const used = Object.entries(implementations)
    .map(([plugin, { types, actions }]) => `${plugin} ${Object.keys(types).length} types and ${Object.keys(actions).length} actions`);
  write(`VOCABULARY PASSED: ${used.join(', ')}; record ${input.out}\n`);
  return 0;
}

if (import.meta.main) process.exitCode = run(process.argv.slice(2));
