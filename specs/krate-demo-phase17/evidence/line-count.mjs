// The line counts of Krate Demo Phase 17 (specs/krate-demo-phase17 tasks.md T003): FR-018 and SC-009, and the "no
// machinery" half of FR-007 and FR-012.
// Run: node specs/krate-demo-phase17/evidence/line-count.mjs [--ref <commit>] [--base <commit>]
//
//   --ref    count that commit; without it the working tree, untracked files included
//   --base   what "added" is compared with; without it the phase base of records/start.md, and with --ref alone the
//            same commit, so nothing counts as added
//
// Declarations: presentation_parameter_texts.h, and presentation_schema.cpp up to the end of the element table. The
// rest: every other line of a presentation_* file below the plugin's src/, and every line added inside a
// `#if KRATE_PRESENTATION_API` block of another file there (between the #if and its #endif, an #else included). Blank
// and comment lines count.
//
// Prints JSON, the table for compliance.md and the findings. Exit codes:
//   0  no finding. A figure above its target is marked "needs a reason" and is no finding (ruling Q7)
//   1  a function body among the declarations, no single element table, or machinery in a plugin. With --ref,
//      machinery is reported and not fatal: the state before the move is full of it
//   2  nothing counted: a wrong argument or an unknown commit
// Reads files and runs git; writes nothing.
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { parseArgs } from 'node:util';

const REPO_ROOT = path.resolve(import.meta.dirname, '../../..');
const PLUGINS = ['profundum', 'seraphis'];
const HELPER_DIR = 'plugins/shared/src/presentation/helper';
export const TARGETS = { profundum: 842, seraphis: 917, total: 9441 };
// FR-018's table at 35e8f2c53: declarations, the rest, total.
const BEFORE = { profundum: [955, 3656, 4611], seraphis: [846, 3984, 4830] };

// ---- C++ text ---------------------------------------------------------------------------------------------------

const TOKENS = new RegExp([
  /\/\/[^\n]*|\/\*[\s\S]*?\*\//, /R"(?<tag>[^()\\\s]{0,16})\([\s\S]*?\)\k<tag>"/, /"(?:\\.|[^"\\\n])*"/,
  /(?<![0-9a-fA-F])'(?:\\.|[^'\\\n])+'/,
].map((token) => token.source).join('|'), 'g');
const blank = (text) => text.replace(/[^\n]/g, ' ');
// Comments and literals become spaces. Offsets and lines stay.
const codeOf = (text) => text.replace(TOKENS, blank);
const withoutDirectives = (code) => code.replace(/^[ \t]*#(?:[^\n]*\\\n)*[^\n]*/gm, blank);

const lineAt = (text, offset) => text.slice(0, offset).split('\n').length;
const countLines = (text) => text.split('\n').length - (text.endsWith('\n') || text === '' ? 1 : 0);

// The offset behind the bracket that closes the one at `open`.
function closingOf(code, open) {
  let depth = 0;
  for (let i = open; i < code.length; ++i) {
    if ('([{'.includes(code[i])) ++depth;
    else if (')]}'.includes(code[i]) && --depth === 0) return i + 1;
  }
  return code.length;
}

const FUNCTION_TAIL = /^\s*(?:(?:const|volatile|mutable|noexcept|override|final|&&?)\s*)*(?:->[^{};=]*)?$/;
const LAMBDA_WITHOUT_PARAMETERS = /(?:^|[=(,]|\breturn)\s*\[[^[\]]*\]$/;
const DECLARING_FUNCTION =
  /^(?:\[\[[^\]]*\]\]\s*|(?:inline|static)\s+)*constexpr\s+(?:(?:inline|static)\s+)*[\w:]*(?:Row|Key|Place|Area)\s+\w+\s*\(/;

// Does the text in front of a `{` make it a function body?
function opensBody(head) {
  if (LAMBDA_WITHOUT_PARAMETERS.test(head)) return true;
  const close = head.lastIndexOf(')');
  return close >= 0 && FUNCTION_TAIL.test(head.slice(close + 1));
}

// `constexpr <row, key or place> name(...) {` and nothing else. A place is an EnclosingPlace or the plugin's own
// struct of a parent and a place, which Profundum calls an area.
function declares(head) {
  const start = DECLARING_FUNCTION.exec(head);
  return start !== null && FUNCTION_TAIL.test(head.slice(closingOf(head, start[0].length - 1)));
}

// The function bodies that FR-018 does not allow among declarations: [{ line, head }].
export function functionBodies(text) {
  const code = withoutDirectives(codeOf(text));
  const found = [];
  const open = [];   // the open brackets: { bracket, start }, start = where the present statement begins
  let start = 0;
  for (let i = 0; i < code.length; ++i) {
    const c = code[i];
    if (c === ';') {
      start = i + 1;
    } else if (c === '(' || c === '[') {
      open.push({ bracket: c, start });
    } else if (c === ')' || c === ']') {
      open.pop();
    } else if (c === '{') {
      const raw = code.slice(start, i);
      const head = raw.trim();
      // An empty head behind a `}` is a constructor's body behind a braced initialiser.
      if (opensBody(head) || (head === '' && code.slice(0, i).trimEnd().endsWith('}'))) {
        if (!declares(head)) {
          const at = head === '' ? i : start + raw.length - raw.trimStart().length;
          found.push({ line: lineAt(code, at), head: head.replace(/\s+/g, ' ').slice(0, 100) });
        }
        i = closingOf(code, i) - 1;
        start = i + 1;
      } else {
        open.push({ bracket: c, start });
        start = i + 1;
      }
    } else if (c === '}') {
      // Inside parentheses (a braced default argument) the statement goes on; otherwise a new one begins.
      const opened = open.pop();
      start = open.length > 0 && open.at(-1).bracket !== '{' ? opened?.start ?? i + 1 : i + 1;
    }
  }
  return found;
}

const ROW_TABLE = new RegExp([
  /\bto_array\s*<\s*[\w:]*Row\s*>\s*\(/, /\barray\s*<\s*[\w:]*Row\s*,[^<>;]*>\s*\w+\s*(?:=\s*)?\{/,
  /\b\w*Row\s+\w+\s*\[[^\]]*\]\s*(?:=\s*)?\{/,
].map((form) => form.source).join('|'), 'g');

// The last line of each element table: the line of the `;` that ends it.
function tableEnds(text) {
  const code = withoutDirectives(codeOf(text));
  return [...code.matchAll(ROW_TABLE)].map((match) => {
    const close = closingOf(code, match.index + match[0].length - 1);
    return lineAt(code, code.indexOf(';', close));
  });
}

// ---- Machinery (SC-009) -----------------------------------------------------------------------------------------

// Types, not uses: a plugin may stop a timer of the product in a guarded line, but it may not own one of its own.
const MACHINERY = [
  ['mutex', /\b(?:\w+_)?mutex\b|\b[A-Z]\w*Mutex\b|\b(?:scoped_lock|lock_guard|unique_lock|shared_lock)\b/g],
  ['timer', /\b(?:[A-Z]\w*)?Timer(?:[A-Z]\w*)?\b/g],
  // Any name with "queue" in it, a deque, or a container of operations, requests or functions.
  ['queue', new RegExp([
    /\b\w*[Qq]ueue\w*|\bdeque\b/,
    /\b(?:vector|list|array|map|set)\s*<(?:[^<>;{}]|<[^<>]*>|<)*?\b(?:\w*(?:Operation|Request)\w*|std::function\b)/,
  ].map((form) => form.source).join('|'), 'g')],
];
const CLASS_HEAD = /(?<!\benum\s+)\b(?:class|struct)\s+(?:\[\[[^\]]*\]\]\s*)?[\w:]+(?:\s+final)?\s*:(?!:)([^{;]+)\{/dg;
const isProvider = (name) => /^I?PresentationProvider$/.test(name);
// VSTGUI's classes (CView, CControl, ...) and the shared and product views, which end with what they are.
const isView = (name) => (/^C[A-Z]\w+$/.test(name) && name !== 'CBaseObject')
  || /(?:View|Container|Control|Button|Knob|Slider|Strip|Display|Indicator|Label|Browser|Menu)$/.test(name);

// The machinery in a C++ text: [{ kind, line, text }], one per kind and line. `inScope(line)` limits it.
export function machineryIn(text, inScope = () => true) {
  const code = codeOf(text);
  const lines = text.split('\n');
  const hits = new Map();
  const add = (kind, offset) => {
    const line = lineAt(code, offset);
    if (inScope(line)) hits.set(`${kind}:${line}`, { kind, line, text: lines[line - 1].trim() });
  };
  for (const [kind, pattern] of MACHINERY) {
    for (const match of code.matchAll(pattern)) add(kind, match.index);
  }
  for (const match of code.matchAll(CLASS_HEAD)) {
    for (const base of match[1].matchAll(/\w+/g)) {
      const offset = match.indices[1][0] + base.index;
      if (isProvider(base[0])) add('provider', offset);
      else if (isView(base[0])) add('view class', offset);
    }
  }
  return [...hits.values()].sort((a, b) => a.line - b.line);
}

// The lines inside the `#if KRATE_PRESENTATION_API` blocks of a text.
function guardedLines(text) {
  const inside = new Set();
  let depth = 0;   // of the preprocessor blocks, counted from the guard
  codeOf(text).split('\n').forEach((line, index) => {
    if (depth > 0) {
      if (/^\s*#\s*if/.test(line)) ++depth;
      else if (/^\s*#\s*endif\b/.test(line)) --depth;
      if (depth > 0) inside.add(index + 1);
    } else if (/^\s*#\s*if.*\bKRATE_PRESENTATION_API\b/.test(line)) {
      depth = 1;
    }
  });
  return inside;
}

// ---- Reading ----------------------------------------------------------------------------------------------------

// The files of a commit, or of the working tree when `ref` is null, and what they add to `base`.
function openSource(root, ref, base) {
  const git = (...args) => execFileSync('git', args, {
    cwd: root, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 64 * 1024 * 1024,
  });
  const names = (output) => output.split('\0').filter((name) => name !== '');
  const untracked = (dir) => (ref === null ? names(git('ls-files', '-z', '--others', '--exclude-standard', '--', dir)) : []);
  return {
    list: (dir) => (ref === null
      ? [...new Set([...names(git('ls-files', '-z', '--', dir)), ...untracked(dir)])]
        .filter((file) => fs.existsSync(path.join(root, file)))
      : names(git('ls-tree', '-r', '-z', '--name-only', ref, '--', dir))).sort(),
    read: (file) => (ref === null ? fs.readFileSync(path.join(root, file), 'utf8') : git('show', `${ref}:${file}`))
      .replaceAll('\r\n', '\n'),
    // file -> isAdded(line)
    added: (dir) => {
      const found = new Map(untracked(dir).map((file) => [file, () => true]));
      const diff = git('-c', 'core.quotepath=off', 'diff', '-U0', '--no-renames', '--no-color', '--no-ext-diff',
        '--no-textconv', '--src-prefix=a/', '--dst-prefix=b/', base, ...(ref === null ? [] : [ref]), '--', dir).split('\n');
      let ranges = [];
      for (let i = 0; i < diff.length; ++i) {
        const hunk = /^@@ -\d+(?:,(\d+))? \+(\d+)(?:,(\d+))? @@/.exec(diff[i]);
        if (hunk !== null) {
          const [removed, first, count] = [Number(hunk[1] ?? 1), Number(hunk[2]), Number(hunk[3] ?? 1)];
          ranges.push([first, first + count]);
          i += removed + count;   // the hunk's own lines, which may look like a header
        } else if (diff[i].startsWith('+++ b/')) {
          const own = [];
          ranges = own;
          found.set(diff[i].slice('+++ b/'.length).replace(/\t$/, ''),
            (line) => own.some(([from, to]) => line >= from && line < to));
        }
      }
      return found;
    },
  };
}

// ---- Counting ---------------------------------------------------------------------------------------------------

const sum = (numbers) => numbers.reduce((a, b) => a + b, 0);

function countPlugin(source, plugin) {
  const src = `plugins/${plugin}/src`;
  const textsFile = `${src}/controller/presentation_parameter_texts.h`;
  const schemaFile = `${src}/controller/presentation_schema.cpp`;
  const isPresentationFile = (file) => path.posix.basename(file).startsWith('presentation_');
  const problems = [];
  const machinery = [];
  const restFiles = {};
  let texts = 0;
  let table = 0;

  const checkDeclarations = (file, declarations) => {
    for (const { line, head } of functionBodies(declarations)) {
      problems.push(`${file}:${line}: a function body among the declarations: ${head}`);
    }
  };
  const files = source.list(src).filter(isPresentationFile);
  for (const file of [textsFile, schemaFile]) {
    if (!files.includes(file)) problems.push(`${file}: not there`);
  }
  for (const file of files) {
    const text = source.read(file);
    machinery.push(...machineryIn(text).map((hit) => ({ file, ...hit })));
    if (file === textsFile) {
      texts = countLines(text);
      checkDeclarations(file, text);
    } else if (file === schemaFile) {
      const ends = tableEnds(text);
      if (ends.length !== 1) problems.push(`${file}: ${ends.length} element tables, exactly one is expected`);
      table = ends[0] ?? 0;
      checkDeclarations(file, text.split('\n').slice(0, table).join('\n'));
      restFiles[file] = countLines(text) - table;
    } else {
      restFiles[file] = countLines(text);
    }
  }
  for (const [file, isAdded] of source.added(src)) {
    if (isPresentationFile(file) || !/\.(?:h|hpp|inl|c|cpp)$/.test(file)) continue;
    const text = source.read(file);
    const guarded = guardedLines(text);
    const counted = [...guarded].filter(isAdded).length;
    if (counted === 0) continue;
    restFiles[file] = counted;
    machinery.push(...machineryIn(text, (line) => guarded.has(line) && isAdded(line)).map((hit) => ({ file, ...hit })));
  }
  const declarations = texts + table;
  const rest = sum(Object.values(restFiles));
  return { figures: { texts, table, declarations, rest, total: declarations + rest, restFiles }, problems, machinery };
}

function count(source) {
  const plugins = {};
  const problems = [];
  const machinery = [];
  for (const plugin of PLUGINS) {
    const counted = countPlugin(source, plugin);
    plugins[plugin] = counted.figures;
    problems.push(...counted.problems);
    machinery.push(...counted.machinery);
  }
  const helperFiles = Object.fromEntries(source.list(HELPER_DIR).map((file) => [file, countLines(source.read(file))]));
  const helper = { total: sum(Object.values(helperFiles)), files: helperFiles };
  const total = helper.total + sum(PLUGINS.map((plugin) => plugins[plugin].total));
  const needsReason = PLUGINS.filter((plugin) => plugins[plugin].rest > TARGETS[plugin]);
  if (total > TARGETS.total) needsReason.push('total');
  return { plugins, helper, total, needsReason, problems, machinery };
}

const figure = (number) => number.toLocaleString('en-US');

function tableOf({ plugins, helper, total, needsReason }) {
  const row = (...cells) => `| ${cells.join(' | ')} |`;
  const target = (key) => `${key === 'total' ? 'fewer than' : 'at most'} ${figure(TARGETS[key])}${needsReason.includes(key) ? ', needs a reason' : ''}`;
  const lines = [
    row('', 'Declarations', 'The rest', 'Total', 'Before: declarations / rest / total', 'Target'),
    '|---|---|---|---|---|---|',
    ...PLUGINS.map((plugin) => {
      const { declarations, rest, total: all } = plugins[plugin];
      return row(plugin[0].toUpperCase() + plugin.slice(1), figure(declarations), figure(rest), figure(all),
        BEFORE[plugin].map(figure).join(' / '), `rest ${target(plugin)}`);
    }),
    row('Helper', '', '', figure(helper.total), '0', ''),
    row('All three', '', '', figure(total), figure(TARGETS.total), `total ${target('total')}`),
  ];
  for (const plugin of PLUGINS.filter((name) => needsReason.includes(name))) {
    lines.push('', `Files behind the rest of ${plugin}:`,
      ...Object.entries(plugins[plugin].restFiles).sort((a, b) => b[1] - a[1]).map(([file, n]) => `- ${file}: ${figure(n)}`));
  }
  return lines.join('\n');
}

async function commitsToCompare(argv, root) {
  const { ref, base } = parseArgs({ args: argv, options: { ref: { type: 'string' }, base: { type: 'string' } } }).values;
  const commit = (name) => {
    try {
      return execFileSync('git', ['rev-parse', '--verify', '--quiet', '--end-of-options', `${name}^{commit}`],
        { cwd: root, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
    } catch {
      throw new Error(`"${name}" is no commit of ${root}`);
    }
  };
  const phaseBase = async () => (await import('./lane-common.mjs')).phaseBase();
  return { ref: ref === undefined ? null : commit(ref), base: commit(base ?? ref ?? await phaseBase()) };
}

// Counts and prints; returns the exit code. `root` is the repository, `write` takes the output.
export async function run(argv, { root = REPO_ROOT, write = (part) => process.stdout.write(part) } = {}) {
  let commits;
  try {
    commits = await commitsToCompare(argv, root);
  } catch (error) {
    write(`LINE COUNT NOT STARTED: ${error.message}\nusage: line-count.mjs [--ref <commit>] [--base <commit>]\n`);
    return 2;
  }
  const { ref, base } = commits;
  const result = count(openSource(root, ref, base));
  const { problems, machinery } = result;
  write(`${JSON.stringify({ ref, base, ...result }, null, 2)}\n\n${tableOf(result)}\n\n`);
  for (const problem of problems) write(`${problem}\n`);
  for (const { file, line, kind, text } of machinery) write(`${file}:${line}: ${kind}: ${text}\n`);
  const failed = problems.length > 0 || (machinery.length > 0 && ref === null);
  write(`LINE COUNT ${failed ? 'FAILED' : 'PASSED'}: ${problems.length} problem(s) among the declarations, `
    + `${machinery.length} line(s) of machinery${machinery.length > 0 && ref !== null ? ' (not fatal with --ref)' : ''}\n`);
  return failed ? 1 : 0;
}

if (import.meta.main) process.exitCode = await run(process.argv.slice(2));
