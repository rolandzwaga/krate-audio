// The check of the implementer's guide against the code, and of the contract's Phase 17 proofs
// (specs/krate-demo-phase17 tasks.md T123): SC-001, SC-021, FR-045.
// Run: node --test specs/krate-demo-phase17/evidence/guide.test.mjs
//
// A rule is a function over texts that returns the problems it finds. Each test calls it first on seeded negatives, which
// must be reported, then on a small guide in the right form, which must have none, and then on the tree. What the guide
// must name is read from the code and from the source plan, never from a copy here: hooks and checks from the probe's
// header, error codes and types from the contract header, the ten principles from addendum section 16.
// Reads files and runs `git ls-files`; writes nothing.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { abs, REPO_ROOT } from './lane-common.mjs';

const GUIDE = 'specs/krate-demo/contracts/presentation-implementers-guide.md';
const CONTRACT = 'specs/krate-demo/contracts/presentation-api.md';
const SPEC = 'specs/krate-demo-phase17/spec.md';
const SOURCE_PLAN = 'specs/ai_vst_demo_production_system_plan.md';
const CONTRACT_HEADER = 'plugins/shared/src/presentation/presentation_contract.h';
const PROBE_HEADER = 'tests/test_helpers/presentation_conformance_run.h';
const NEGATIVES_DIR = 'apps/krate-demo/fixture-plugin/tests';
const PLUGINS = ['plugins/profundum', 'plugins/seraphis'];

const PARTS = 11;
const PROOF_ROWS = 27;
const HOOK_ROWS = 16;

// Where a name in the guide may come from.
const CODE_DIRS = ['plugins/shared/', 'plugins/profundum/', 'plugins/seraphis/', 'tests/test_helpers/', 'apps/krate-demo/fixture-plugin/',
  'apps/krate-demo/host/', 'cmake/', 'tools/', '.github/workflows/'];
const CODE_FILE = /\.(?:h|cpp|c|mm|cmake|js|mjs|ts|yml|uidesc)$|(?:^|\/)CMakeLists\.txt$/;

// ---- Reading ----------------------------------------------------------------------------------------------------

const lf = (text) => text.replaceAll('\r\n', '\n');
const read = (rel) => lf(fs.readFileSync(abs(rel), 'utf8'));
const once = (compute) => {
  let result;
  return () => (result ??= { value: compute() }).value;
};
const squeeze = (text) => text.replace(/\s+/g, ' ').trim();
const repeated = (names) => [...new Set(names.filter((name, i) => names.indexOf(name) !== i))];

const lsFiles = (...args) => execFileSync('git', ['ls-files', ...args], {
  cwd: REPO_ROOT, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 64 * 1024 * 1024,
}).split('\n').filter((line) => line !== '');

// The files of the working tree, committed or not, without the ignored ones.
const repoFiles = once(() => {
  const deleted = new Set(lsFiles('--deleted'));
  return lsFiles('--cached', '--others', '--exclude-standard').filter((file) => !deleted.has(file));
});

/** A list of files as a tree to look paths up in, case-sensitive: { files, folders, names }. */
function treeOf(files) {
  const folders = new Set();
  for (const file of files) {
    for (let dir = path.posix.dirname(file); dir !== '.'; dir = path.posix.dirname(dir)) folders.add(dir);
  }
  return { files: new Set(files), folders, names: new Set(files.map((file) => path.posix.basename(file))) };
}
const repoTree = once(() => treeOf(repoFiles()));

const codeWords = once(() => {
  const words = new Set();
  for (const file of repoFiles()) {
    if (file !== 'CMakeLists.txt' && !(CODE_FILE.test(file) && CODE_DIRS.some((dir) => file.startsWith(dir)))) continue;
    for (const [word] of read(file).matchAll(/[A-Za-z_]\w*/g)) words.add(word);
  }
  return words;
});

// ---- Markdown ---------------------------------------------------------------------------------------------------

const FENCE = /^[ \t]*```[^\n]*\n([\s\S]*?)^[ \t]*```[ \t]*$/gm;
const withoutFences = (text) => text.replace(FENCE, '');
const fences = (text) => [...text.matchAll(FENCE)].map((m) => m[1]);
/** The inline code of a text, fenced blocks left out. */
const codeSpans = (text) => [...withoutFences(text).matchAll(/(?<!`)(`+)(?!`)([\s\S]*?[^`])\1(?!`)/g)].map((m) => squeeze(m[2]));
const plain = (text) => squeeze(text.replace(/[`*]/g, ''));

/** The tables of a text: [{ header, rows }], every row a list of cells. */
function tablesOf(text) {
  const tables = [];
  let block = [];
  for (const line of [...withoutFences(text).split('\n'), '']) {
    if (line.trimStart().startsWith('|')) {
      block.push(line.trim().replace(/^\||(?<!\\)\|$/g, '').split(/(?<!\\)\|/).map((cell) => cell.trim()));
      continue;
    }
    if (block.length > 2 && block[1].every((cell) => /^:?-+:?$/.test(cell))) tables.push({ header: block[0], rows: block.slice(2) });
    block = [];
  }
  return tables;
}

const hasHeader = (table, ...cells) => table.header.map((cell) => plain(cell).toLowerCase()).join('|') === cells.join('|');

/** The parts `## 1. …`, `## 2. …` of a guide: [{ number, text }]. */
const partsOf = (guide) => guide.split(/^(?=## )/m).flatMap((text) => {
  const number = /^## (\d+)\. \S/.exec(text)?.[1];
  return number ? [{ number: Number(number), text }] : [];
});
const partOf = (guide, number) => partsOf(guide).find((part) => part.number === number)?.text ?? '';

/** The text of one `## ` section, from its heading to the next one; null when there is none. */
const sectionOf = (text, heading) => text.split(/^(?=## )/m).find((section) => section.startsWith(`## ${heading}`)) ?? null;

/** Paragraphs, list items and table rows, each on one line. */
const blocksOf = (text) => text.split(/\n[ \t]*\n|\n(?=[ \t]*(?:[-*+|]|\d+\.)[ \t]?)/).map(squeeze).filter((block) => block !== '');

// ---- What the code says -----------------------------------------------------------------------------------------

const withoutComments = (code) => code.replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*/g, '');

/** The types a C++ header declares. */
const typesOf = (header) => new Set([...withoutComments(header)
  .matchAll(/^(?:enum class|struct|class|using) (\w+)(?= ?[:{=\n])/gm)].map((m) => m[1]));

function errorCodesOf(header) {
  const names = /struct WireNameTable<ErrorCode> \{[^{}]*kNames\{([^{}]*)\}/.exec(header)?.[1] ?? '';
  return [...names.matchAll(/"([^"]+)"/g)].map((m) => m[1]);
}

/** Every check of the probe with its group: Map name -> group. */
function checksOf(header) {
  const groups = new Map([...header.matchAll(/constexpr std::string_view (k\w+Group) = "([^"]+)"/g)].map((m) => [m[1], m[2]]));
  return new Map([...header.matchAll(/ConformanceCheck\{\s*\.name = "([^"]+)",\s*\.group = (\w+)/g)].map((m) => [m[1], groups.get(m[2])]));
}

/** The members of a struct: [{ name, type }]. */
function membersOf(header, struct) {
  const body = new RegExp(`^struct ${struct} \\{\\n([\\s\\S]*?)^\\};`, 'm').exec(withoutComments(header))?.[1] ?? '';
  let flat = body.replace(/\{[^{}]*\}/g, '');
  for (let before = ''; before !== flat;) [before, flat] = [flat, flat.replace(/<[^<>]*>/g, '')];
  return flat.split(';').map(squeeze).filter((line) => line !== '').flatMap((line) => {
    const [, type, names] = /^(\S+) (.+)$/.exec(line);
    return names.split(',').map((name) => ({ name: name.trim(), type }));
  });
}

/** The hooks: Map member -> the members of its own struct, as `audio.processBlock`; empty for a plain hook. */
const hooksOf = (header) => new Map(membersOf(header, 'PresentationConformanceHooks')
  .map(({ name, type }) => [name, membersOf(header, type).map((inner) => `${name}.${inner.name}`)]));

/** The bold names of the ten principles of addendum section 16. */
const principlesOf = (plan) => [...(sectionOf(plan, '16. Design Principles') ?? '').matchAll(/^\d+\. \*\*(.+?):?\*\*/gm)].map((m) => m[1]);

/** The checks that a negatives file expects, in both spellings the files use. */
const expectedChecksOf = (code) => [...withoutComments(code)
  .matchAll(/\.expectedCheck = "([^"]+)"|\brow\(\s*"(?:[^"\\]|\\.)*",\s*"([^"]+)"/g)].map((m) => m[1] ?? m[2]);

/** The contract rows that the spec's table under FR-046 lists. */
const proofRowsOf = (spec) => (tablesOf(spec).find((table) => hasHeader(table, 'contract row', 'behaviour, in short', 'check', 'seeded negative'))
  ?.rows ?? []).map((cells) => cells[0]);

const facts = once(() => {
  const contractHeader = read(CONTRACT_HEADER);
  const probe = read(PROBE_HEADER);
  return {
    types: typesOf(contractHeader), errors: errorCodesOf(contractHeader), checks: checksOf(probe), hooks: hooksOf(probe),
    principles: principlesOf(read(SOURCE_PLAN)),
  };
});

// ---- The rules --------------------------------------------------------------------------------------------------

function partProblems(guide) {
  const numbers = partsOf(guide).map((part) => part.number);
  const wanted = Array.from({ length: PARTS }, (_, i) => i + 1);
  return numbers.join() === wanted.join() ? [] : [`the guide has the parts ${numbers.join(', ') || '(none)'}, required are 1 to ${PARTS} in order`];
}

/** Part 1 (SC-001): ten rows; the first six name types of the contract header, in that file; every row has a path. */
function contentProblems(guide, { types }) {
  const table = tablesOf(partOf(guide, 1)).find((t) => hasHeader(t, '#', 'sdk content', 'name', 'path'));
  if (!table) return ['part 1 has no table "# | SDK content | Name | Path"'];
  const problems = table.rows.map((cells) => cells[0]).join() === '1,2,3,4,5,6,7,8,9,10'
    ? [] : [`the table of part 1 has the rows ${table.rows.map((cells) => cells[0]).join(', ')}, required are 1 to 10`];
  table.rows.forEach(([number, , name = '', place = ''], i) => {
    if (codeSpans(place).length === 0) problems.push(`row ${number} of part 1 gives no path`);
    if (name === '') problems.push(`row ${number} of part 1 gives no name`);
    if (i >= 6) return;
    if (codeSpans(name).length === 0) problems.push(`row ${number} of part 1 names no type`);
    for (const type of codeSpans(name).filter((span) => !types.has(span))) {
      problems.push(`row ${number} of part 1: ${type} is no type of ${CONTRACT_HEADER}`);
    }
    if (!codeSpans(place).includes(CONTRACT_HEADER)) problems.push(`row ${number} of part 1 does not give ${CONTRACT_HEADER}`);
  });
  return problems;
}

/** Part 3: one table whose first column holds each error code once, with every other cell filled. */
function errorProblems(guide, { errors }) {
  const codeIn = (cells) => codeSpans(cells[0])[0];
  const tables = tablesOf(partOf(guide, 3)).filter((table) => table.rows.some((cells) => errors.includes(codeIn(cells))));
  if (tables.length !== 1) return [`part 3 has ${tables.length} tables of error codes, required is one`];
  const named = tables[0].rows.map(codeIn);
  return [
    ...errors.filter((code) => !named.includes(code)).map((code) => `part 3 lacks the error code ${code}`),
    ...named.filter((code) => !errors.includes(code)).map((code) => `part 3 names ${code}, which is no error code`),
    ...repeated(named).map((code) => `part 3 has ${code} twice`),
    ...tables[0].rows.filter((cells) => cells.some((cell) => cell === '')).map((cells) => `part 3 has an empty cell at ${codeIn(cells)}`),
  ];
}

// The table of hooks says so in its header.
const hasHook = (header) => header.some((cell) => /hook/i.test(cell));

// The names in a cell that look like a check:their first segment is the first segment of a check.
const checkNamesIn = (text, checks) => {
  const families = new Set([...checks.keys()].map((name) => name.split('.')[0]));
  return codeSpans(text).filter((span) => /^\w+\.\w+$/.test(span) && families.has(span.split('.')[0]));
};

/** Part 7: every group with every check of it, and no check that does not exist. */
function checkProblems(guide, { checks }) {
  const groups = new Set(checks.values());
  const rows = tablesOf(partOf(guide, 7)).filter((table) => !hasHook(table.header)
    && table.rows.some((cells) => cells.some((cell) => groups.has(plain(cell))) && cells.some((cell) => checkNamesIn(cell, checks).length > 0)))
    .flatMap((table) => table.rows);
  if (rows.length === 0) return ['part 7 has no table of the groups and their checks'];
  const problems = [];
  const named = new Map();
  let group; // a row with an empty group cell belongs to the row above it
  for (const cells of rows) {
    const own = cells.map(plain).find((cell) => groups.has(cell));
    if (own === undefined && plain(cells[0]) !== '' && checkNamesIn(cells[0], checks).length === 0) {
      problems.push(`part 7 names the group "${plain(cells[0])}", which does not exist`);
    }
    group = own ?? group;
    for (const name of cells.flatMap((cell) => checkNamesIn(cell, checks))) {
      if (!checks.has(name)) problems.push(`part 7 names the check ${name}, which does not exist`);
      else if (checks.get(name) !== group) problems.push(`part 7 has ${name} under ${group}, its group is ${checks.get(name)}`);
      named.set(name, group);
    }
  }
  const namedGroups = rows.flatMap((cells) => cells.map(plain));
  return [
    ...problems,
    ...[...groups].filter((name) => !namedGroups.includes(name)).map((name) => `part 7 lacks the group ${name}`),
    ...[...checks.keys()].filter((name) => !named.has(name)).map((name) => `part 7 lacks the check ${name}`),
  ];
}

/** Part 7: sixteen rows of hooks that name every member of the hooks struct. */
function hookProblems(guide, { hooks }) {
  const known = (span) => hooks.has(span) || [...hooks.values()].some((inner) => inner.includes(span));
  const namesIn = (cells) => cells.flatMap(codeSpans).map((span) => span.replace(/\(\)$/, ''));
  const tables = tablesOf(partOf(guide, 7)).filter((table) => hasHook(table.header) && table.rows.some((cells) => namesIn(cells).some(known)));
  if (tables.length !== 1) return [`part 7 has ${tables.length} tables of hooks, required is one`];
  const { rows } = tables[0];
  const named = new Set(rows.flatMap(namesIn));
  const problems = rows.length === HOOK_ROWS ? [] : [`the table of hooks has ${rows.length} rows, required are ${HOOK_ROWS}`];
  for (const cells of rows.filter((row) => !namesIn(row).some(known))) problems.push(`the hook "${plain(cells[0])}" names no member of the hooks struct`);
  for (const [hook, inner] of hooks) {
    if (named.has(hook)) continue;
    const missing = inner.filter((name) => !named.has(name));
    if (inner.length === 0 || missing.length === inner.length) problems.push(`the table of hooks lacks ${hook}`);
    else problems.push(...missing.map((name) => `the table of hooks lacks ${name}`));
  }
  for (const name of named) {
    if (/^\w+\.\w+$/.test(name) && hooks.has(name.split('.')[0]) && !known(name)) problems.push(`the table of hooks names ${name}, which does not exist`);
  }
  return problems;
}

/** Part 7: what a further plugin writes by hand, and that it is not copied from the element table. */
function shortListProblems(guide) {
  const wanted = [/\bidentifiers?\b/i, /\bparents?\b/i, /\bviews?\b/i, /\b(?:not|never)\b[^.]*\b(?:copied|copy)\b/i, /\belement table\b/i];
  const blocks = blocksOf(withoutFences(partOf(guide, 7))).filter((block) => /short list/i.test(block));
  if (blocks.length === 0) return ['part 7 does not state the short list that a further plugin writes'];
  if (blocks.some((block) => wanted.every((pattern) => pattern.test(block)))) return [];
  return ['part 7 names the short list, but not what it holds (identifier, parent, how to find the view) and that it is not copied from the element table'];
}

/** Part 9: what is not served, each with the phase that may add it. */
function notServedProblems(guide) {
  const blocks = blocksOf(withoutFences(partOf(guide, 9)));
  return [['scroll containers', /scroll[ _]containers?/i], ['timed panels', /timed panels?/i], ['panel_shape_not_served', /panel_shape_not_served/]]
    .filter(([, pattern]) => !blocks.some((block) => pattern.test(block) && /\bPhases? \d+/.test(block)))
    .map(([name]) => `part 9 does not name ${name} with the phase that may add it`);
}

/** Part 10: the ten principles of the source plan, each with what holds it. */
function principleProblems(guide, { principles }) {
  const table = tablesOf(partOf(guide, 10)).find((t) => hasHeader(t, '#', 'principle', 'held by'));
  if (!table) return ['part 10 has no table "# | Principle | Held by"'];
  const said = table.rows.map((cells) => plain(cells[1] ?? '').toLowerCase());
  return [
    ...(table.rows.length === principles.length ? [] : [`part 10 has ${table.rows.length} principles, required are ${principles.length}`]),
    ...principles.filter((name) => !said.some((cell) => cell.startsWith(name.toLowerCase()))).map((name) => `part 10 lacks the principle "${name}"`),
    ...table.rows.filter((cells) => (cells[2] ?? '') === '').map((cells) => `part 10 does not say what holds "${plain(cells[1] ?? '')}"`),
  ];
}

// "a/{b,c}.h" -> "a/b.h", "a/c.h"
function expandBraces(word) {
  const m = /^(.*?)\{([^{}]*,[^{}]*)\}(.*)$/.exec(word);
  return m ? m[2].split(',').flatMap((part) => expandBraces(`${m[1]}${part}${m[3]}`)) : [word];
}
const globOf = (word) => new RegExp(`^${word.split(/(<[^<>]*>|\*+)/)
  .map((part, i) => (i % 2 === 0 ? part.replace(/[.+?^${}()|[\]\\]/g, '\\$&') : (part === '**' ? '.*' : '[^/]*'))).join('')}$`);

function exists(place, { files, folders }) {
  const isFolder = place.endsWith('/');
  const bare = place.replace(/\/$/, '');
  if (bare.startsWith('extern/') && !/[<*]/.test(bare)) return fs.existsSync(abs(bare)); // a submodule: git lists its folder only
  if (!/[<*]/.test(bare)) return folders.has(bare) || (!isFolder && files.has(bare));
  const pattern = globOf(bare);
  return [...folders, ...(isFolder ? [] : files)].some((entry) => pattern.test(entry));
}

const PATH_WORD = /^[\w.*<{][\w.*<>{},|+-]*\/(?:[\w.*<>{},|+-]+\/?)*$/;
const FILE_NAME = /^[\w.*<>{},-]+\.(?:h|cpp|mjs|js|ts|json|md|uidesc|txt|xsl|ps1|cmake|yml|tsv)$/;
// Not in a fresh checkout: what a build writes.
const MADE_BY_A_BUILD = /^build[^/]*\//;

const wordsOf = (code) => code.split(/\s+/)
  .map((word) => word.replace(/^["'(]+|["'),;]+$/g, '').replace(/(?::\d+(?:-\d+)?)$/, '').replace(/\.$/, ''));

/**
 * The paths of a text that do not exist: every word with a slash and every file name in inline code, and in fenced blocks
 * the words that start with a folder of the repository. A path is relative to one of `roots`. `<name>` and `*` stand for
 * any text; `only` picks the words to look at.
 */
function pathProblems(text, tree, { roots = [''], only = () => true } = {}) {
  const inline = codeSpans(text).filter((span) => !span.startsWith('#include')).flatMap(wordsOf);
  const fenced = fences(text).flatMap(wordsOf).filter((word) => tree.folders.has(word.split('/')[0]));
  const missing = [];
  for (const word of new Set([...inline, ...fenced].filter(only))) {
    if (PATH_WORD.test(word) && !MADE_BY_A_BUILD.test(word)) {
      if (!expandBraces(word).every((one) => roots.some((root) => exists(root + one, tree)))) missing.push(`the path ${word} does not exist`);
    } else if (FILE_NAME.test(word)) {
      const found = (one) => (/[<*]/.test(one) ? [...tree.names].some((name) => globOf(one).test(name)) : tree.names.has(one));
      if (!expandBraces(word).every(found)) missing.push(`there is no file named ${word}`);
    }
  }
  return missing;
}

// "A name such as `knob_12` or `left_panel` … is wrong": examples of what not to write are not in the code.
const WRONG_EXAMPLES = /\bsuch as\s+`[^`]+`(?:(?:,|\s+or)\s+`[^`]+`)*[^.`]*\bwrong\b/g;

/**
 * The names in inline code that the code does not have: `Type`, `Type::member`, `function()`, `reason_code`. Left out are
 * examples that the guide itself calls wrong.
 */
function nameProblems(text, words) {
  const names = codeSpans(text.replace(WRONG_EXAMPLES, '')).filter((span) => /^[A-Za-z_]\w*(?:(?:::|\.|->)\w+)*(?:\(\))?$/.test(span) && !FILE_NAME.test(span));
  return [...new Set(names)].filter((name) => name.replace(/\(\)$/, '').split(/::|\.|->/).some((part) => !words.has(part)))
    .map((name) => `the code has no ${name}`);
}

/**
 * A plugin's CLAUDE.md: every path of its section "Presentation API", and every presentation file that the rest of the
 * document names (plan R13).
 */
function claudeProblems(text, plugin, tree) {
  const section = sectionOf(text, 'Presentation API');
  if (section === null) return [`${plugin}/CLAUDE.md has no section "Presentation API"`];
  const roots = ['', `${plugin}/`, `${plugin}/src/`];
  const rest = text.replace(section, '');
  return [
    ...pathProblems(section, tree, { roots }),
    ...pathProblems(rest, tree, { roots, only: (word) => /presentation_/.test(word) }),
  ].map((problem) => `${plugin}/CLAUDE.md: ${problem}`);
}

/** The "Proved by" rows of the contract that name Phase 17, against the spec's list, the probe and the negatives. */
function proofProblems(contract, { rows, checks, expected }) {
  const table = tablesOf(sectionOf(contract, 'Proved by') ?? '').find((t) => plain(t.header.at(-1)) === 'Proved by');
  if (!table) return ['the contract has no table "Proved by"'];
  const ours = table.rows.filter((cells) => /\bPhase 17\b/.test(cells.at(-1)));
  const ids = ours.map((cells) => cells[0]);
  const problems = [
    ...(rows.length === PROOF_ROWS ? [] : [`the spec lists ${rows.length} contract rows, required are ${PROOF_ROWS}`]),
    ...rows.filter((id) => !ids.includes(id)).map((id) => `the contract row ${id} does not name Phase 17`),
    ...ids.filter((id) => !rows.includes(id)).map((id) => `the contract row ${id} names Phase 17 and is not in the table of FR-046`),
    ...repeated(ids).map((id) => `the contract has the row ${id} twice`),
  ];
  for (const cells of ours) {
    const proof = cells.at(-1);
    const named = checkNamesIn(proof.slice(proof.search(/\bPhase 17\b/)), checks);
    if (named.length === 0) problems.push(`the contract row ${cells[0]} names no check of the probe after "Phase 17"`);
    for (const name of named) {
      if (!checks.has(name)) problems.push(`the contract row ${cells[0]} names the check ${name}, which does not exist`);
      else if (!expected.has(name)) problems.push(`the contract row ${cells[0]} names ${name}, which no seeded negative expects`);
    }
  }
  return problems;
}

// ---- The small guide that the seeded negatives break ---------------------------------------------------------------

const SEED = {
  types: new Set(['IProvider', 'ApiVersion', 'ElementType', 'ActionRequest', 'PresentationEvent', 'ErrorCode']),
  errors: ['unknown_element', 'operation_timeout'],
  checks: new Map([['errors.code', 'interface'], ['tabs.selected', 'behaviour'], ['tabs.hidden_subtree', 'behaviour'], ['wait.guard', 'any']]),
  hooks: new Map([...Array.from({ length: HOOK_ROWS - 1 }, (_, i) => [`hook${i + 1}`, []]), ['audio', ['audio.processBlock', 'audio.hostEdits']]]),
  principles: ['Semantic, not positional', 'Versioned contract'],
};
const SEED_TREE = treeOf(['plugins/shared/src/presentation/presentation_contract.h', 'plugins/shared/src/presentation/helper/presentation_service.h',
  'plugins/shared/src/presentation/helper/presentation_service.cpp', 'plugins/demo/src/controller/controller.cpp', 'tools/lint.js']);

const table = (header, rows) => [`| ${header.join(' | ')} |`, `|${'---|'.repeat(header.length)}`, ...rows.map((row) => `| ${row.join(' | ')} |`)].join('\n');
const code = (names) => names.map((name) => `\`${name}\``).join(', ');
const swap = (text, from, to) => {
  assert.ok(text.includes(from), `the seed holds ${from}`);
  return text.replace(from, to);
};

const SHORT_LIST = 'A further plugin writes a short list by hand: identifier, parent, how to find the view. It is not copied from the element table.';
const seedParts = [
  table(['#', 'SDK content', 'Name', 'Path'], Array.from({ length: 10 }, (_, i) => [i + 1, `Content ${i + 1}`,
    `\`${[...SEED.types][i] ?? 'PresentationService'}\``, `\`${i < 6 ? CONTRACT_HEADER : 'plugins/shared/src/presentation/helper/'}\``])),
  'Versioning.',
  table(['Code', 'When', 'Helper'], SEED.errors.map((name) => [`\`${name}\``, 'then', 'yes'])),
  'Lifecycle.', 'Identifiers.', 'The schema.',
  [table(['Group', 'Checks'], [...new Set(SEED.checks.values())].map((group) => [`\`${group}\``,
    code([...SEED.checks.keys()].filter((name) => SEED.checks.get(name) === group))])),
  table(['Hook', 'Members'], [...SEED.hooks.keys()].map((name, i) => [`What it is ${i + 1}`, `\`${name}\``])),
  SHORT_LIST].join('\n\n'),
  'The build.',
  '- Scroll containers: Phase 19.\n- Timed panels: Phase 20.\n- A panel that leaves no single rectangle\n  (`panel_shape_not_served`): Phase 20.',
  table(['#', 'Principle', 'Held by'], SEED.principles.map((name, i) => [i + 1, `**${name}**`, 'a lint'])),
  'The examples.',
];
const seedGuide = seedParts.map((text, i) => `## ${i + 1}. Part\n\n${text}\n`).join('\n');

/** The rule reports each broken text with a problem that matches its pattern, and nothing on the sound one. */
function assertSeeds(rule, sound, negatives) {
  for (const [from, to, pattern] of negatives) {
    const problems = rule(swap(sound, from, to));
    assert.ok(problems.some((problem) => pattern.test(problem)), `"${from}" -> "${to}" gives ${pattern}: ${JSON.stringify(problems)}`);
  }
  assert.deepEqual(rule(sound), [], 'the sound seed has no problem');
}

const guideText = () => {
  assert.ok(fs.existsSync(abs(GUIDE)), `${GUIDE} does not exist`);
  return read(GUIDE);
};

// ---- The tests --------------------------------------------------------------------------------------------------

test('the facts are read from the code, and none of them is empty', () => {
  const { types, errors, checks, hooks, principles } = facts();
  assert.ok(types.has('IPresentationProvider') && types.has('ElementType') && types.has('OperationId'), [...types].join(' '));
  assert.equal(types.has('kApiVersion'), false);
  assert.equal(errors.length, 10, errors.join(' '));
  assert.equal(principles.length, 10, principles.join('; '));
  assert.equal(checks.size, read(PROBE_HEADER).match(/ConformanceCheck\{/g).length, 'every check of the header is read');
  assert.deepEqual([...new Set(checks.values())], ['interface', 'behaviour', 'schema', 'lifecycle', 'threading', 'any']);
  for (const hook of ['openEditor', 'closeEditor', 'tick', 'zoom', 'audio', 'counters', 'forbiddenOutsideSchema', 'hangGuard']) {
    assert.ok(hooks.has(hook), `${hook} is among ${[...hooks.keys()].join(' ')}`);
  }
  assert.ok(hooks.get('audio').includes('audio.processBlock'), hooks.get('audio').join(' '));
  assert.ok([...hooks].every(([name, inner]) => /^\w+$/.test(name) && inner.every((one) => /^\w+\.\w+$/.test(one))), [...hooks.keys()].join(' '));
});

test('the guide has its eleven parts in order', () => {
  assertSeeds(partProblems, seedGuide, [['## 9. Part', '## Part', /parts 1, 2, .* 8, 10, 11,/], ['## 2. Part', '## 3. Part', /parts 1, 3, 3,/]]);
  assert.deepEqual(partProblems(guideText()), []);
});

test('part 1 places the ten SDK contents, and the first six names are types of the contract header (SC-001)', () => {
  const rule = (guide) => contentProblems(guide, SEED);
  assertSeeds(rule, seedGuide, [
    ['`ErrorCode`', '`ErrorCode`, `NoSuchType`', /row 6 .*NoSuchType is no type/],
    ['`ActionRequest`', '`kApiVersion`', /row 4 .*kApiVersion is no type/],
    ['`ActionRequest`', 'requests', /row 4 of part 1 names no type/],
    ['| Content 8 | `PresentationService` |', '| Content 8 | |', /row 8 of part 1 gives no name/],
    ['| 10 | Content 10 | `PresentationService` | `plugins/shared/src/presentation/helper/` |\n', '', /required are 1 to 10/],
    [`\`IProvider\` | \`${CONTRACT_HEADER}\``, '`IProvider` | somewhere', /row 1 of part 1 gives no path/],
    ['SDK content', 'Thing', /no table/],
  ]);
  assert.deepEqual(contentProblems(guideText(), facts()), []);
});

test('part 3 has the ten error codes of the contract', () => {
  assertSeeds((guide) => errorProblems(guide, SEED), seedGuide, [
    ['| `operation_timeout` | then | yes |\n', '', /lacks the error code operation_timeout/],
    ['`operation_timeout`', '`operation_timed_out`', /operation_timed_out, which is no error code/],
    ['`operation_timeout`', '`unknown_element`', /unknown_element twice/],
    ['| `operation_timeout` | then |', '| `operation_timeout` | |', /empty cell at operation_timeout/],
  ]);
  assert.deepEqual(errorProblems(guideText(), facts()), []);
});

test('part 7 has every group and every check of the probe', () => {
  assertSeeds((guide) => checkProblems(guide, SEED), seedGuide, [
    ['| `any` | `wait.guard` |\n', '', /lacks the group any/],
    ['`tabs.selected`, ', '', /lacks the check tabs\.selected/],
    ['`tabs.selected`', '`tabs.chosen`', /tabs\.chosen, which does not exist/],
    ['`errors.code`', '`errors.code`, `wait.guard`', /wait\.guard under interface, its group is any/],
    ['| `any` |', '| `anything` |', /group "anything", which does not exist/],
  ]);
  assert.deepEqual(checkProblems(guideText(), facts()), []);
});

test('part 7 has sixteen rows of hooks and every member of the hooks struct', () => {
  const rule = (guide) => hookProblems(guide, SEED);
  assertSeeds(rule, seedGuide, [
    ['`hook3`', '`hook2`', /lacks hook3$/],
    ['`hook3`', 'nothing', /"What it is 3" names no member/],
    ['| What it is 16 | `audio` |\n', '', /15 rows, required are 16/],
    ['`audio`', '`audio.processBlock`', /lacks audio\.hostEdits/],
    ['`audio`', '`audio`, `audio.gone`', /audio\.gone, which does not exist/],
  ]);
  assert.deepEqual(rule(swap(seedGuide, '`audio`', '`audio.processBlock`, `audio.hostEdits`')), [], 'the inner members stand for the hook');
  assert.deepEqual(hookProblems(guideText(), facts()), []);
});

test('part 7 states the short list that a further plugin writes by hand', () => {
  assertSeeds(shortListProblems, seedGuide, [
    [SHORT_LIST, 'A further plugin fills the hooks.', /does not state the short list/],
    [' It is not copied from the element table.', '', /names the short list, but not/],
    ['identifier, parent, how', 'identifier, how', /names the short list, but not/],
  ]);
  assert.deepEqual(shortListProblems(guideText()), []);
});

test('part 9 names what the helper does not serve, each with the phase that may add it', () => {
  assertSeeds(notServedProblems, seedGuide, [
    ['- Scroll containers: Phase 19.\n', '', /scroll containers/],
    ['Timed panels: Phase 20', 'Timed panels: later', /timed panels/],
    ['`panel_shape_not_served`', '`other`', /panel_shape_not_served/],
  ]);
  assert.deepEqual(notServedProblems(guideText()), []);
});

test('part 10 has the ten principles of addendum section 16, each with what holds it', () => {
  assertSeeds((guide) => principleProblems(guide, SEED), seedGuide, [
    ['| 2 | **Versioned contract** | a lint |\n', '', /lacks the principle "Versioned contract"/],
    ['**Versioned contract** | a lint |', '**Versioned contract** | |', /what holds "Versioned contract"/],
  ]);
  assert.deepEqual(principleProblems(guideText(), facts()), []);
});

test('every path that the guide gives exists', () => {
  const sound = 'See `plugins/shared/src/presentation/helper/`, `plugins/shared/src/presentation/helper/presentation_service.{h,cpp}`,\n'
    + '`plugins/<plugin>/src/controller/controller.cpp:12-30`, `presentation_contract.h` and `node tools/lint.js --self-test`.\n'
    + '```bash\nnode tools/lint.js --out F:/tmp/x\n```\n';
  assertSeeds((text) => pathProblems(text, SEED_TREE), sound, [
    ['helper/`', 'helpers/`', /path plugins\/shared\/src\/presentation\/helpers\/ does not/],
    ['{h,cpp}', '{h,mm}', /presentation_service\.\{h,mm\} does not/],
    ['controller.cpp:12-30', 'Controller.cpp:12-30', /Controller\.cpp does not/],
    ['`presentation_contract.h`', '`presentation_contracts.h`', /no file named presentation_contracts\.h/],
    ['`node tools/lint.js', '`node tools/lints.js', /path tools\/lints\.js does not/],
    ['\nnode tools/lint.js', '\nnode tools/gone.js', /path tools\/gone\.js does not/],
    ['`plugins/shared/src/presentation/helper/`', '`src/controller/controller.cpp`', /path src\/controller\/controller\.cpp does not/],
  ]);
  assert.ok(pathProblems('`tools/no-such-tool.js`', repoTree()).length === 1, 'the real tree lacks a made-up file');
  const guide = guideText();
  assert.ok(codeSpans(guide).some((span) => span.includes('/')), 'the guide gives paths');
  assert.deepEqual(pathProblems(guide, repoTree()), []);
});

test('every name that the guide gives is in the code', () => {
  const words = new Set(['PresentationService', 'openEditor', 'view_not_bound']);
  assertSeeds((text) => nameProblems(text, words), 'See `PresentationService::openEditor()`, `view_not_bound` and `<area>.<name>`. A name such as `knob_12` or `left_panel` is wrong.', [
    ['openEditor', 'openTheEditor', /no PresentationService::openTheEditor\(\)/],
    ['is wrong', 'is right', /no knob_12/],
    ['`view_not_bound`', '`view_not_found`', /no view_not_found/],
  ]);
  assert.deepEqual(nameProblems('`NoSuchPresentationClass`', codeWords()), ['the code has no NoSuchPresentationClass']);
  assert.deepEqual(nameProblems(guideText(), codeWords()), []);
});

test('every path of the "Presentation API" sections of both plugin documents exists', () => {
  const sound = '# Demo\n\nSee `src/controller/controller.cpp`.\n\n## Presentation API (builds)\n\nIn `src/controller/` and `tools/lint.js`.\n\n## Other\n\n`src/gone.cpp`\n';
  assertSeeds((text) => claudeProblems(text, 'plugins/demo', SEED_TREE), sound, [
    ['`src/controller/`', '`src/controller/presentation_provider.h`', /path src\/controller\/presentation_provider\.h does not/],
    ['`tools/lint.js`', '`tools/gone.js`', /path tools\/gone\.js does not/],
    ['`src/gone.cpp`', '`ui/presentation_overlays.h`', /path ui\/presentation_overlays\.h does not/],
    ['## Presentation API', '## Presentation', /no section "Presentation API"/],
  ]);
  assert.deepEqual(PLUGINS.flatMap((plugin) => claudeProblems(read(`${plugin}/CLAUDE.md`), plugin, repoTree())), []);
});

test('every "Proved by" row of the contract that names Phase 17 names a check that a seeded negative expects', () => {
  const row = (id, proof) => `| ${id} | behaviour | Phase 3, \`errors.old\`; ${proof} |`;
  const sound = ['## Proved by', '', '| FR | Behaviour | Proved by |', '|---|---|---|',
    ...Array.from({ length: PROOF_ROWS }, (_, i) => row(`FR-${100 + i}`, `Phase 17 check \`errors.code\`, evidence \`ds7.jsonl:${i}\``)),
    '| FR-200 | behaviour | Phase 11 |', ''].join('\n');
  const seed = { rows: Array.from({ length: PROOF_ROWS }, (_, i) => `FR-${100 + i}`), checks: SEED.checks, expected: new Set(['errors.code']) };
  assertSeeds((text) => proofProblems(text, seed), sound, [
    ['Phase 17 check `errors.code`', 'Phase 17', /row FR-100 names no check/],
    ['Phase 17 check `errors.code`', 'Phase 17 check `errors.codes`', /row FR-100 names the check errors\.codes, which does not exist/],
    ['Phase 17 check `errors.code`', 'Phase 17 check `wait.guard`', /row FR-100 names wait\.guard, which no seeded negative expects/],
    ['Phase 17 check `errors.code`', 'Phase 13', /row FR-100 does not name Phase 17/],
    ['| FR-200 | behaviour | Phase 11 |', row('FR-200', 'Phase 17 check `errors.code`'), /row FR-200 names Phase 17 and is not in the table/],
  ]);
  assert.deepEqual(expectedChecksOf('// row("a", "not.this")\nrow("a \\"b\\"",\n  "tabs.selected", f), {.expectedCheck = "wait.guard"}'),
    ['tabs.selected', 'wait.guard']);

  const negatives = repoFiles().filter((file) => file.startsWith(`${NEGATIVES_DIR}/`) && /\/fixture_conformance_negatives_\w+_test\.cpp$/.test(file))
    .map((file) => ({ file, expects: expectedChecksOf(read(file)) }));
  assert.equal(negatives.length, 6, 'the six files of seeded negatives');
  for (const { file, expects } of negatives) assert.ok(expects.length > 0, `${file} expects a check`);
  const expected = new Set(negatives.flatMap(({ expects }) => expects));
  assert.deepEqual(proofProblems(read(CONTRACT), { rows: proofRowsOf(read(SPEC)), checks: facts().checks, expected }), []);
});
