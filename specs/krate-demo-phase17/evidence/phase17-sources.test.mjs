// The source, document and scope checks of Krate Demo Phase 17 (specs/krate-demo-phase17 tasks.md T124): SC-002, SC-004,
// the diff half of SC-007, SC-009 (through line-count.mjs), SC-015, SC-017, SC-022, SC-026, the source half of SC-034,
// and the rules of plan §7.7.
// Run: node --test specs/krate-demo-phase17/evidence/phase17-sources.test.mjs
//
// One test per rule. A rule is a function over text, file lists or a history that returns the problems it finds. Each
// test calls it first on seeded negatives, which must be reported, and then on the tree, which must have none. A rule
// that has nothing to look at reports that as a problem. "The phase" is the range from the phase base (records/start.md)
// to the commit that adds the closing verdict to compliance.md; while that commit does not exist, to HEAD plus the
// working tree.
// Rules over C++ text read the code without its comments, unless the test's name says otherwise.
// The model is specs/krate-demo-phase13/evidence/phase13-sources.test.mjs, which cannot be imported: its tests would run.
// Reads files and runs git; writes nothing.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { phaseBase, RECORDS_DIR, REPO_ROOT } from './lane-common.mjs';
import { functionBodies, machineryIn, run as runLineCount } from './line-count.mjs';

const PHASE = 17;
const PRODUCTS = ['profundum', 'seraphis'];
const SHARED = 'plugins/shared/src/presentation';
const HELPER = `${SHARED}/helper`;
const HELPER_TARGET = 'krate_presentation_helper';
const TEST_HELPERS = 'tests/test_helpers';
const APP = 'apps/krate-demo/';
const FIXTURE = `${APP}fixture-plugin`;
const FIXTURE_TESTS = `${FIXTURE}/tests`;
const PHASE_DIR = 'specs/krate-demo-phase17';
const EVIDENCE = `${PHASE_DIR}/evidence`;
const COMPLIANCE = `${PHASE_DIR}/compliance.md`;
const STATEMENTS = `${EVIDENCE}/compliance-statements.md`;
const OPTION = 'KRATE_PRESENTATION_API';
const presentationTestsOf = (plugin) => `plugins/${plugin}/tests/unit/presentation`;

const isUnder = (file, entries) => entries.some((entry) => (/[/.]$/.test(entry) ? file.startsWith(entry) : file === entry));

// ---- Reading ----------------------------------------------------------------------------------------------------

const lf = (text) => text.replaceAll('\r\n', '\n');
const git = (...args) => execFileSync('git', ['-c', 'core.quotepath=off', ...args], {
  cwd: REPO_ROOT, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 64 * 1024 * 1024,
});
const lines = (text) => text.split('\n').filter((line) => line !== '');
const textAt = (commit, file) => lf(git('show', `${commit}:${file}`));
const once = (compute) => {
  let result;
  return () => (result ??= { value: compute() }).value;
};
const baseName = (file) => file.split('/').at(-1);
const flat = (text) => text.replace(/\s+/g, ' ').trim();

const isClosingReport = (text) => /overall status\W*COMPLETE/i.test(text);

// The commit that adds the closing verdict to compliance.md, or null.
const closingCommit = once(() => lines(git('log', '--reverse', '--diff-filter=AM', '--format=%H', '--', COMPLIANCE))
  .find((commit) => isClosingReport(textAt(commit, COMPLIANCE))) ?? null);

// The files of the phase's end: the closing commit, or the working tree with its untracked files.
const phaseFileNames = once(() => {
  if (closingCommit() !== null) return lines(git('ls-tree', '-r', '--name-only', closingCommit()));
  return [...new Set(lines(git('ls-files', '--cached', '--others', '--exclude-standard')))]
    .filter((file) => fs.existsSync(path.join(REPO_ROOT, file)));
});
const exists = (file) => phaseFileNames().includes(file);
const readFile = (file) => (closingCommit() === null
  ? lf(fs.readFileSync(path.join(REPO_ROOT, file), 'utf8')) : textAt(closingCommit(), file));
// A document that does not exist yet reads as empty, so that its rule names everything it lacks.
const readOrEmpty = (file) => (exists(file) ? readFile(file) : '');

const CPP = /\.(?:h|cpp)$/;
const filesWhere = (keep) => phaseFileNames().filter(keep).sort().map((file) => ({ file, text: readFile(file) }));
const filesUnder = (dir, pattern = CPP) => filesWhere((file) => file.startsWith(`${dir}/`) && pattern.test(baseName(file)));

// ---- The phase's changes ----------------------------------------------------------------------------------------

const NAME_STATUS = ['--no-renames', '--name-status'];
const changesOf = (nameStatus) => lines(nameStatus).map((line) => {
  const [status, file] = line.split('\t');
  return { status, file };
});
const untracked = once(() => lines(git('ls-files', '--others', '--exclude-standard')).map((file) => ({ status: 'A', file })));

// What the phase changed as a whole: [{ status, file }].
const phaseChanges = once(() => (closingCommit() !== null
  ? changesOf(git('diff', ...NAME_STATUS, phaseBase(), closingCommit()))
  : [...changesOf(git('diff', ...NAME_STATUS, phaseBase())), ...untracked()]));

// The same range commit by commit: [{ id, subject, changes }]. What is not committed counts as a commit of this phase.
const phaseCommits = once(() => {
  const end = closingCommit() ?? 'HEAD';
  const log = git('log', '--reverse', '--topo-order', ...NAME_STATUS, '--format=%x00%h%x09%s', `${phaseBase()}..${end}`);
  const commits = log.split('\0').slice(1).map((entry) => {
    const [head, ...changes] = lines(entry);
    const [id, subject] = head.split('\t');
    return { id, subject, changes: changesOf(changes.join('\n')) };
  });
  if (closingCommit() !== null) return commits;
  const pending = [...changesOf(git('diff', ...NAME_STATUS, 'HEAD')), ...untracked()];
  return [...commits, { id: 'the working tree', subject: `phase ${PHASE}`, changes: pending }];
});

const phasesNamed = (subject) => [...subject.matchAll(/\bphases?\s+(\d+(?:(?:\s*,\s*|\s+and\s+|\s+to\s+)\d+)*)/gi)]
  .flatMap((m) => m[1].match(/\d+/g).map(Number));
const isOfAnotherPhase = ({ subject }) => phasesNamed(subject).length > 0 && !phasesNamed(subject).includes(PHASE);
// PD9: true when every commit that touches the file names another phase and not this one.
function isOnlyAnotherPhases(file, commits) {
  const touching = commits.filter(({ changes }) => changes.some((change) => change.file === file));
  return touching.length > 0 && touching.every(isOfAnotherPhase);
}

// ---- C++ text ---------------------------------------------------------------------------------------------------

const TOKENS = new RegExp([
  /(?<raw>R"(?<tag>[^()\\\s]{0,16})\([\s\S]*?\)\k<tag>")/, /(?<string>"(?:\\.|[^"\\\n])*")/,
  /(?<char>(?<![0-9A-Fa-f])'(?:\\.|[^'\\\n])+')/, /(?<comment>\/\/[^\n]*|\/\*[\s\S]*?\*\/)/,
].map((r) => r.source).join('|'), 'g');

// Blanks comments, and with `strings` also string and character literals. Offsets and lines stay.
const mask = (text, { strings = false } = {}) => text.replace(TOKENS, (token, ...rest) =>
  (strings || rest.at(-1).comment !== undefined ? token.replace(/[^\n]/g, ' ') : token));
const codeOf = (text) => mask(text, { strings: true });

const literalsOf = (text) => [...text.matchAll(TOKENS)].flatMap(({ groups }) => {
  if (groups.raw !== undefined) return [groups.raw.slice(groups.tag.length + 3, -groups.tag.length - 2)];
  return groups.string === undefined ? [] : [groups.string.slice(1, -1)];
});
const includesOf = (text) => [...mask(text).matchAll(/^[ \t]*#[ \t]*include[ \t]*[<"]([^>"\n]+)[>"]/gm)].map((m) => m[1]);

// The offset after the bracket that closes the one at `open`; the end of the text when it never closes.
function afterClosing(code, open) {
  let depth = 0;
  for (let i = open; i < code.length; ++i) {
    if ('([{'.includes(code[i])) ++depth;
    else if (')]}'.includes(code[i]) && --depth === 0) return i + 1;
  }
  return code.length;
}
const inBrackets = (code, open) => code.slice(open + 1, afterClosing(code, open) - 1);

// The text without comments and with every `#if KRATE_PRESENTATION_API` resolved as OFF. Any other use of the option
// (#ifdef, a compound condition) and an #elif of such a block are left in, so they show as a difference.
function offText(text) {
  const open = [];  // of each open #if: { option, dropped }
  const kept = [];
  for (const line of mask(text).split('\n')) {
    const [, word, condition] = /^\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b\s*(.*?)\s*$/.exec(line) ?? [];
    const isDropped = () => open.some(({ dropped }) => dropped);
    if (word?.startsWith('if')) {
      const option = word === 'if' && condition === OPTION;
      if (!option && !isDropped()) kept.push(line);
      open.push({ option, dropped: option });
      continue;
    }
    const top = word === 'endif' ? open.pop() : open.at(-1);
    if (top?.option && (word === 'else' || word === 'elif')) top.dropped = false;
    if (top?.option && (word === 'else' || word === 'endif')) continue;
    if (!isDropped()) kept.push(line);
  }
  return kept.join('\n');
}

// Without the white space that means nothing: string literals keep theirs, two words keep one space between them.
const TOKENS_AND_SPACE = new RegExp(`${TOKENS.source}|\\s+`, 'g');
const compact = (code) => code.trim().replace(TOKENS_AND_SPACE, (token, ...rest) => {
  if (/\S/.test(token)) return token;
  const [offset, whole] = rest.slice(-3);
  return /^\w\w$/.test(whole[offset - 1] + whole[offset + token.length]) ? ' ' : '';
});

// ---- Rule 1: CMake (SC-002, FR-002) -----------------------------------------------------------------------------

// The commands of a CMake text: [{ name, args, conditions, fn }]. `conditions` are the open if() conditions, `fn` is the
// function the command stands in, or null.
function cmakeCommands(text) {
  const code = text.replace(/"(?:\\[\s\S]|[^"\\])*"|#[^\n]*/g, (token) => (token[0] === '#' ? '' : token));
  const commands = [];
  const conditions = [];
  let fn = null;
  const call = /\b([A-Za-z_]\w*)\s*\(/g;
  for (let m = call.exec(code); m !== null; m = call.exec(code)) {
    const open = call.lastIndex - 1;
    const args = inBrackets(code, open).split(/[\s;]+/).filter((arg) => arg !== '');
    call.lastIndex = afterClosing(code, open);
    const name = m[1].toLowerCase();
    if (name === 'if') conditions.push(args.join(' '));
    else if (name === 'elseif') conditions.splice(-1, 1, args.join(' '));
    else if (name === 'else') conditions.splice(-1, 1, `NOT (${conditions.at(-1)})`);
    else if (name === 'endif') conditions.pop();
    else if (name === 'function' || name === 'macro') fn = { name: args[0].toLowerCase(), params: args.slice(1) };
    else if (name === 'endfunction' || name === 'endmacro') fn = null;
    else commands.push({ name, args, conditions: [...conditions], fn });
  }
  return commands;
}

// The commands with each call of a function of these files replaced by what the function does.
function expanded(commands) {
  const inFunction = commands.filter(({ fn }) => fn !== null);
  return commands.filter(({ fn }) => fn === null).flatMap((command) => {
    const body = inFunction.filter(({ fn }) => fn.name === command.name);
    return body.length === 0 ? [command] : body.map((inner) => ({
      ...inner,
      conditions: [...command.conditions, ...inner.conditions],
      args: inner.args.map((arg) => inner.fn.params.reduce(
        (text, param, i) => text.replaceAll(`\${${param}}`, command.args[i] ?? ''), arg)),
    }));
  });
}

const DEFINES_TARGET = ['add_library', 'add_executable', 'smtg_add_vst3plugin'];
const WITHOUT_HELPER = ['krate_demo_host', 'krate_presentation_vst3', 'krate_demo_fixture_core'];
const WITH_HELPER = ['profundum_core', 'seraphis_core', 'shared_tests'];

function cmakeProblems(files) {
  const commands = expanded(files.flatMap(({ text }) => cmakeCommands(text)));
  const defined = (target) => commands.filter(({ name, args }) => DEFINES_TARGET.includes(name) && args[0] === target);
  const wordsOf = (args) => args.flatMap((arg) => arg.match(/[\w.+-]+/g) ?? []);
  const links = commands.filter(({ name }) => name === 'target_link_libraries')
    .map(({ args }) => ({ target: args[0], libraries: wordsOf(args.slice(1)) }));
  // The way from `target` to the helper over the link lines, or null.
  const wayToHelper = (target, way = []) => {
    if (target === HELPER_TARGET) return [...way, target];
    if (way.includes(target)) return null;
    return links.filter((link) => link.target === target).flatMap(({ libraries }) => libraries)
      .map((library) => wayToHelper(library, [...way, target])).find((found) => found !== null) ?? null;
  };
  const isHelpers = (arg) => arg.includes(HELPER_TARGET) || arg.includes('presentation/helper/');
  const problems = [HELPER_TARGET, ...WITHOUT_HELPER, ...WITH_HELPER].filter((target) => defined(target).length !== 1)
    .map((target) => `${target} is defined ${defined(target).length} times`);
  problems.push(...commands.filter(({ args, conditions }) => args.some(isHelpers) && !conditions.includes(OPTION))
    .map(({ name, args }) => `${name}(${args[0]} ...) names the helper outside if(${OPTION})`));
  problems.push(...WITHOUT_HELPER.map((target) => wayToHelper(target)).filter((way) => way !== null)
    .map((way) => `${way[0]} links the helper: ${way.join(' -> ')}`));
  problems.push(...links.filter(({ target, libraries }) => libraries.includes(HELPER_TARGET) && !WITH_HELPER.includes(target))
    .map(({ target }) => `${target} names the helper in its link line`));
  problems.push(...WITH_HELPER.filter((target) => wayToHelper(target) === null).map((target) => `${target} does not link the helper`));
  if (commands.some(({ name, args }) => name === 'link_libraries' && args.some(isHelpers))) {
    problems.push('link_libraries() gives the helper to every target');
  }
  return problems;
}

// ---- Rules 2 and 3: the helper, the plugins and dsp/ (SC-004) -----------------------------------------------------

// Runs `rule(file, text)` over the files. Nothing to look at is itself a problem.
function overFiles(files, rule) {
  if (files.length === 0) return ['no file to check'];
  return files.flatMap(({ file, text }) => rule(file, text).map((problem) => `${file}: ${problem}`));
}
const named = (code, pattern) => [...new Set([...code.matchAll(pattern)].map((m) => m[0]))];

const WIN32_HEADER = new RegExp('^(?:windows|windowsx|windef|winbase|winuser|wingdi|winnt|commctrl|commdlg|shellapi|'
  + 'shlobj|shlwapi|objbase|ole2|olectl|dwmapi|uxtheme)\\.h$', 'i');
const isWin32Include = (include) => WIN32_HEADER.test(baseName(include)) || /(?:^|\/)platform\/win32\//i.test(include);
const WIN32_TYPE = new RegExp('\\b(?:HWND|HINSTANCE|HMODULE|HDC|HMENU|HFONT|HBITMAP|HCURSOR|HICON|HBRUSH|HRGN|HKEY|'
  + 'HMONITOR|HANDLE|HRESULT|LRESULT|WPARAM|LPARAM|DWORD|UINT|LPC?W?STR|WNDCLASS(?:EX)?[AW]?|WNDPROC|WINAPI|CALLBACK|'
  + 'RECT|POINT|MSG|PAINTSTRUCT|_?WIN(?:32|64))\\b', 'g');
const win32Problems = (files) => overFiles(files, (_file, text) => [
  ...includesOf(text).filter(isWin32Include).map((include) => `includes the Win32 header ${include}`),
  ...named(codeOf(text), WIN32_TYPE).map((name) => `names ${name}`),
]);

const FORBIDDEN_CALLS = /\b(?:showTooltip|beginEdit|performEdit|endEdit|setParamNormalized)\b/g;
const forbiddenCallProblems = (files) => overFiles(files, (_file, text) =>
  named(codeOf(text), FORBIDDEN_CALLS).map((name) => `names ${name}`));

// The last word of each base class of each class in the text: [{ name, bases }].
const CLASS_WITH_BASES = /(?<!\benum\s+)\b(?:class|struct)\s+((?:[^:;{}()]|::|\([^()]*\))*?)\s*:(?!:)([^{;]*)\{/g;
const classesOf = (text) => [...codeOf(text).matchAll(CLASS_WITH_BASES)].map(([, name, bases]) => ({
  name: flat(name).replace(/ final$/, ''),
  bases: bases.split(',').map((base) => /(\w+)(?:\s*<[^>]*>)?\s*$/.exec(base)?.[1] ?? ''),
}));
const isViewClass = (name) => (/^C[A-Z]\w+$/.test(name) && name !== 'CBaseObject')
  || /(?:View|Container|Control|Button|Knob|Slider|Display|Menu)$/.test(name);
const viewClassesOf = (text) => classesOf(text).filter(({ bases }) => bases.some(isViewClass)).map(({ name }) => name);

const HELPER_VIEWS = ['PresentationHighlightView', 'PresentationTooltipView'];
function helperViewProblems(files) {
  const views = files.flatMap(({ text }) => viewClassesOf(text));
  return [
    ...HELPER_VIEWS.filter((name) => !views.includes(name)).map((name) => `there is no view class ${name}`),
    ...views.filter((name, i) => !HELPER_VIEWS.includes(name) || views.indexOf(name) !== i).map((name) => `one more view class ${name}`),
  ];
}

const optionTokenProblems = (files) => overFiles(files, (_file, text) => (text.includes(OPTION) ? [`holds ${OPTION}`] : []));

// An identifier with a dot is a hit as a whole token of a literal, one without a dot only as the whole literal.
function identifiersIn(text, ids) {
  return literalsOf(text).flatMap((literal) => [
    ...(!literal.includes('.') && ids.has(literal) ? [literal] : []),
    ...(literal.match(/[A-Za-z0-9_.]+/g) ?? []).map((token) => token.replace(/\.$/, ''))
      .filter((token) => token.includes('.') && ids.has(token)),
  ]);
}
function identifierProblems(files, ids) {
  if (ids.size === 0) return ['no identifier to look for'];
  return overFiles(files, (_file, text) => [...new Set(identifiersIn(text, ids))].map((id) => `holds the element identifier ${id}`));
}

const PAGE_CONSTANT = /\bk(?:\w*[a-z0-9])?(?:Page|Tab)(?![a-z])\w*/g;
function pluginKnowledgeProblems(files, pluginNames, tabLabels) {
  if (pluginNames.length === 0 || tabLabels.length === 0) return ['no name to look for'];
  return overFiles(files, (_file, text) => [
    ...pluginNames.filter((name) => mask(text).toLowerCase().includes(name)).map((name) => `names the plugin ${name}`),
    ...named(codeOf(text), PAGE_CONSTANT).map((name) => `has the page or tab constant ${name}`),
    ...literalsOf(text).filter((literal) => tabLabels.includes(literal)).map((literal) => `holds the tab label "${literal}"`),
  ]);
}

const audioIncludeProblems = (files) => overFiles(files, (_file, text) => includesOf(text)
  .filter((include) => /(?:^|\/)presentation\/|(?:^|\/)presentation_\w+\.h$/i.test(include)).map((include) => `includes ${include}`));

// The seams and functions that only a test may use (FR-011). The first group belongs to presentation_test_seams.{h,cpp};
// each of the second has one declaration and one definition, and nothing else.
const SETS_SEAM = /(?:\.|->)\s*(?:clock|onOperationEnded|holdPanels)\s*=(?!=)|\bseams_?\s*=(?!=)|(?<!\bstruct\s+)\bPresentationTestSeams\s*(?:\w+\s*)?\{\s*[^}\s]/g;
const SEAM_FUNCTIONS = new RegExp('\\bPresentationLockProbe\\s*::\\s*\\w+|\\bPresentationUiThreadCheck\\s*::\\s*(?:checked|violations)\\b|'
  + '\\bScopedExpectedUiThreadViolation\\b|\\bclearProbe\\b|\\bsetAudioThread\\b|\\bPresentationTestAccess\\s*(?:::|\\{)', 'g');
const TEST_FUNCTIONS = ['raiseSchemaGeneration', 'rebindRows'];
// A processor or an engine has clocks and seams of its own: only a file that names the presentation can reach these.
function seamProblems(files) {
  const isSeamFile = (file) => /^presentation_test_seams\./.test(baseName(file));
  const knowsPresentation = ({ file, text }) => /presentation/i.test(file) || /presentation/i.test(mask(text));
  const problems = overFiles(files, (file, text) => {
    const code = codeOf(text);
    return [
      ...(knowsPresentation({ file, text }) ? named(code, SETS_SEAM) : []).map((use) => `sets a test seam: ${flat(use)}`),
      ...(isSeamFile(file) ? [] : named(code, SEAM_FUNCTIONS)).map((use) => `uses the test function ${flat(use)}`),
    ];
  });
  for (const name of TEST_FUNCTIONS) {
    const kinds = files.flatMap(({ file, text }) => {
      const code = codeOf(text);
      return [...code.matchAll(new RegExp(`\\b${name}\\b`, 'g'))].map((m) => {
        const before = code.slice(0, m.index);
        if (file.endsWith('.cpp') && /\bvoid\s+\w+::$/.test(before)) return 'definition';
        if (file.endsWith('.h') && /\bvoid\s+$/.test(before)) return 'declaration';
        problems.push(`${file}: calls ${name}`);
        return 'call';
      });
    });
    for (const kind of ['declaration', 'definition']) {
      const count = kinds.filter((found) => found === kind).length;
      if (count !== 1) problems.push(`${name}: ${count} ${kind}s`);
    }
  }
  return problems;
}

const DELETED_SOURCES = ['controller/presentation_provider', 'controller/presentation_operations', 'controller/presentation_service',
  'controller/presentation_view_state', 'controller/presentation_test_seams', 'ui/presentation_bindings', 'ui/presentation_editor',
  'ui/presentation_menus', 'ui/presentation_overlays'];
function deletedFileProblems(names, stems) {
  if (names.length === 0) return ['no file to check'];
  return names.filter((name) => stems.some((stem) => name.startsWith(`${stem}.`))).map((name) => `${name} is still there`);
}

// The roster test of Seraphis reads the headers of src/ui/ only, so no view class may stand in a .cpp file, and none in
// any presentation file.
const isOutsideRoster = ({ file }) => file.endsWith('.cpp') || baseName(file).startsWith('presentation_');
const rosterProblems = (files) => overFiles(files.filter(isOutsideRoster), (_file, text) =>
  viewClassesOf(text).map((name) => `has the view class ${name}`));

// ---- Rule 4: the tests of this phase (SC-004, last bullet) ---------------------------------------------------------

const inputProblems = (files) => overFiles(files, (_file, text) =>
  named(codeOf(text), /\b(?:ShowWindow\w*|SendInput|mouse_event|keybd_event)\b/g).map((name) => `uses ${name}`));

const isSessionFile = (file) => /^presentation_session\.(?:h|cpp)$/.test(baseName(file));
const MAKES_CONTROLLER_OR_EDITOR = [
  /\bnew\s+(?:::)?(?:\w+::)*(?:Controller|KrateVST3Editor|VST3Editor)\b/,
  /\bmake_(?:unique|shared|owned)\s*<\s*(?:::)?(?:\w+::)*(?:Controller|KrateVST3Editor|VST3Editor)\s*>/,
  /\b(?:Controller|KrateVST3Editor|VST3Editor)\s+\w+\s*[;({=]/,
  /\bController::createInstance\b/, /\bcreateView\s*\(/,
  /\b(?:ConnectedPair|ZoomProbeEditor|openEditorAndCountSharedViews|exerciseEditorZoom|checkPresetStatePaths)\b/,
];
function sessionProblems(files) {
  const makes = (text) => MAKES_CONTROLLER_OR_EDITOR.map((r) => r.exec(codeOf(text))).find(Boolean);
  const problems = overFiles(files, (file, text) => {
    const hit = isSessionFile(file) ? undefined : makes(text);
    return hit ? [`creates a controller or an editor: ${hit[0]}`] : [];
  });
  // The patterns still see how the session class does it; otherwise this rule proves nothing.
  if (!files.some(({ file, text }) => isSessionFile(file) && makes(text))) problems.push('no creation found in the session class');
  return problems;
}

// ---- Rule 5: independence (plan §7.7) -------------------------------------------------------------------------------

// What the probe and the walker may include (FR-019): the standard library, the SDK, VSTGUI, Catch2, the contract, the
// codec, the transport, and each other.
const PROBE_INCLUDE = new RegExp('^(?:[a-z_]+$|pluginterfaces/|vstgui/|catch2/|presentation/presentation_(?:contract|wire_codec)\\.h$|'
  + 'presentation/vst3/|(?:test_helpers/)?presentation_(?:conformance_\\w+|frame_walker)\\.h$)');
const probeIncludeProblems = (files) => overFiles(files, (_file, text) => includesOf(text)
  .filter((include) => !PROBE_INCLUDE.test(include)).map((include) => `includes ${include}`));

const frameListProblems = (files) => overFiles(files, (_file, text) => [
  ...includesOf(text).filter((include) => /(?:^|\/)fixture_/.test(include)).map((include) => `includes ${include}`),
  ...named(mask(text), /\bkElements\b|\bFixtureTestAccess\b|\bget_presentation_schema\b|\b\w*[Tt]ransport\w*/g).map((name) => `names ${name}`),
]);

// Every walk of a fixture test starts from the list of fixture_frame_list.h, as it is or in a local copy of it.
function fixtureWalkProblems(files) {
  const calls = files.flatMap(({ file, text }) => {
    const code = codeOf(text);
    return [...code.matchAll(/\bwalkFrame\s*\(/g)].map((m) => ({ file, code: code.slice(0, m.index), args: inBrackets(code, m.index + m[0].length - 1) }));
  });
  if (calls.length === 0) return ['no call of walkFrame'];
  return calls.filter(({ code, args }) => {
    const list = args.slice(args.lastIndexOf(',') + 1).trim();
    if (/^fixtureFrameList\s*\(\s*\)$/.test(list)) return false;
    const isName = /^\w+$/.test(list);
    return !isName || !new RegExp(`\\b${list}\\s*(?:=\\s*|\\{\\s*)fixtureFrameList\\s*\\(\\s*\\)`).test(code);
  }).map(({ file, args }) => `${file}: walks with another list: ${flat(args)}`);
}

const ORACLE_HEADERS = /(?:^|\/)controller\/presentation_schema\.h$|(?:^|\/)presentation_(?:bindings|editor|provider|service)\.h$/;
const ORACLE_NAMES = ['presentationTable', 'PresentationBindings', 'bindRows', 'viewOfRow', 'unboundRows', 'ElementModel', 'ElementTable',
  'PresentationTestAccess'];
const classTestsOf = (header) => [...codeOf(header).matchAll(/\bbool\s+(\w+)\s*\(\s*const\s+(?:VSTGUI::)?CView\s*&/g)].map((m) => m[1]);
function oracleProblems(files, schemaHeader) {
  const classTests = classTestsOf(schemaHeader);
  if (classTests.length === 0) return ['no class test found in presentation_schema.h'];
  return overFiles(files, (_file, text) => [
    ...includesOf(text).filter((include) => ORACLE_HEADERS.test(include)).map((include) => `includes ${include}`),
    ...[...ORACLE_NAMES, ...classTests].filter((name) => new RegExp(`\\b${name}\\b`).test(codeOf(text))).map((name) => `names ${name}`),
  ]);
}

const WALK_HOOK = /\bwalkEditor\s*=\s*\[[^\]]*\]\s*(?:\([^()]*\)\s*)?(?:->\s*[\w:]+\s*)?\{/g;
function walkHookProblems(files) {
  return overFiles(files, (_file, text) => {
    const code = codeOf(text);
    const assigned = [...code.matchAll(/\bwalkEditor\s*(?:=(?!=)|\{)/g)].length;
    const bodies = [...code.matchAll(WALK_HOOK)].map((m) => flat(inBrackets(code, m.index + m[0].length - 1)));
    if (assigned === 0) return ['sets no walkEditor hook'];
    return [
      ...(assigned === bodies.length ? [] : ['a walkEditor hook is no lambda']),
      ...bodies.filter((body) => !/^return (?:::)?(?:\w+::)*walkLiveEditor ?\([^;{}]*\);$/.test(body))
        .map((body) => `the walkEditor hook does more than call walkLiveEditor: ${body}`),
    ];
  });
}

// Rule 4 of §7.7. `sources`: a plugin's src/. `users`: its presentation_schema.cpp and its oracle, each as one text.
const RETIRED_KEY_TYPES = /\b(?:ViewKeyKind|ViewClass|ViewPlace|ViewType)\b/g;
const TYPE_DECLARATION = /\b(?:enum\s+class|enum\s+struct|enum|struct|class|union)\s+(\w+)[^;{()]*\{/g;
const TYPE_ALIAS = /\busing\s+(\w+)\s*=([^;]*);/g;
const isKeyWord = (name) => /(?:Key|Place|KeyKind|View(?:Class|Kind|Type|ClassTest))$/.test(name);
const usesHelpersKey = (code) => /\b(?:ViewKey|EnclosingPlace)\b/.test(code) || /\bPresentation::/.test(code);
function ownKeyTypes(text) {
  const code = codeOf(text);
  return [
    ...[...code.matchAll(TYPE_DECLARATION)].filter((m) => isKeyWord(m[1]) && !usesHelpersKey(inBrackets(code, m.index + m[0].length - 1))),
    ...[...code.matchAll(TYPE_ALIAS)].filter((m) => isKeyWord(m[1]) && !usesHelpersKey(m[2])),
  ].map((m) => m[1]);
}
const isPresentationFile = ({ file }) => baseName(file).startsWith('presentation_');
const keyTypeProblems = (files) => overFiles(files, (file, text) => [
  ...(isPresentationFile({ file }) ? named(codeOf(text), RETIRED_KEY_TYPES) : []).map((name) => `names ${name}`),
  ...ownKeyTypes(text).filter((name) => isPresentationFile({ file }) || /View|Element/.test(name)).map((name) => `declares its own ${name}`),
]);
const matchingProblems = (files) => overFiles(files, (_file, text) => {
  const code = codeOf(text);
  return [...code.matchAll(/\b(\w+)\s*\(/g)].filter((m) => {
    const parameters = inBrackets(code, m.index + m[0].length - 1);
    return /\b(?:ViewKey|ElementRow)\b/.test(parameters) && /\bC(?:View|Frame|ViewContainer|Control)\b/.test(parameters);
  }).map((m) => `${m[1]} takes a key and a view`);
});
const keyWordProblems = (users) => overFiles(users, (_file, text) => [
  ...(/\bViewKey\b/.test(codeOf(text)) ? [] : ['does not use ViewKey']),
  ...(/\bEnclosingPlace\b|\.\s*inside\b/.test(codeOf(text)) ? [] : ['does not use EnclosingPlace']),
]);

// ---- Rule 6: the probe's time (SC-017) --------------------------------------------------------------------------------

const SLEEPS = /\b(?:sleep_for|sleep_until|Sleep(?:Ex)?|wait_for|wait_until|try_\w+_(?:for|until)|WaitForSingleObject\w*)\b/g;
const OTHER_CLOCKS = /\b(?:system_clock|high_resolution_clock|utc_clock|file_clock|GetTickCount\w*|QueryPerformance\w+|timeGetTime)\b|\bstd::(?:clock|time)\s*\(/g;
const DURATION = /\bchrono::(?:nanoseconds|microseconds|milliseconds|seconds|minutes|hours)\s*(\w*)\s*[({]/g;
const TIME_LITERAL = /(?<![\w.'])\d[\d'.]*(?:ns|us|ms|s|min|h)\b/g;

function timeProblems(files) {
  const values = [];
  const problems = overFiles(files, (file, text) => {
    const code = codeOf(text);
    const found = [...named(code, SLEEPS), ...named(code, OTHER_CLOCKS)].map((name) => `uses ${flat(name)}`);
    // The clock is read for the deadline of a wait and compared with it. Nothing else can measure a time.
    for (const m of code.matchAll(/\bsteady_clock::now\s*\(\s*\)/g)) {
      const [before, after] = [code.slice(0, m.index), code.slice(m.index + m[0].length)];
      const isDeadline = /\bdeadline\s*=\s*(?:std::)?(?:chrono::)?$/.test(before) && /^\s*\+\s*[\w.>()-]*\bhangGuard_?\s*;/.test(after);
      const isCompared = /^\s*[<>]=?\s*deadline\b/.test(after) || /\bdeadline\s*[<>]=?\s*(?:std::)?(?:chrono::)?$/.test(before);
      if (!isDeadline && !isCompared) found.push('reads the clock for something else than the hang guard');
    }
    for (const m of code.matchAll(/\b(?:expect|require|(?:CHECK|REQUIRE)\w*)\s*\(/g)) {
      if (/_clock\b|\bdeadline\b|\belapsed\w*|\bduration_cast\b/.test(inBrackets(code, m.index + m[0].length - 1))) {
        found.push('asserts a measured duration');
      }
    }
    for (const m of code.matchAll(DURATION)) {
      const value = inBrackets(code, m.index + m[0].length - 1).trim();
      const statement = code.slice(0, m.index).split(/[;{}]/).at(-1);
      if (/^\d/.test(value)) values.push(`${file}: ${m[1]}`);
      else if (value !== '' && !/\badvanceClock\b/.test(statement)) found.push(`has the duration ${value} outside the clock hook`);
    }
    values.push(...[...code.matchAll(TIME_LITERAL)].map((m) => `${file}: ${m[0]}`));
    return found;
  });
  if (values.length !== 1 || !values[0].endsWith(': hangGuard')) {
    problems.push(`the default of hangGuard is not the one wall-clock value: ${values.join(', ') || 'none'}`);
  }
  return problems;
}

// ---- Rules 7 and 8: nothing moved, and the scope (SC-026, SC-007, PD9) ---------------------------------------------------

// `files`: { file, before, now }; null where the OFF build has no such file. A file without OFF text may come and go.
function offTextProblems(files) {
  if (files.length === 0) return ['no file to check'];
  const textOf = (text) => (text === null ? '' : compact(offText(text)).replace(/^#pragma once$/, ''));
  return files.filter(({ before, now }) => textOf(before) !== textOf(now)).map(({ file }) => `${file}: its OFF text differs from the phase base`);
}

// The .cpp files that a plugin's CMakeLists.txt names only inside the option: the OFF build does not compile them.
function compiledOnlyWithOption(cmake) {
  const named = cmakeCommands(cmake).flatMap(({ args, conditions }) => args.filter((arg) => /^src\/.*\.cpp$/.test(arg))
    .map((source) => ({ source, withOption: conditions.includes(OPTION) })));
  return named.filter(({ withOption }) => withOption).map(({ source }) => source)
    .filter((source) => named.every((other) => other.source !== source || other.withOption));
}

const FROZEN = [
  ...['src/', 'host/src/', 'authoring/', 'contracts/', 'patterns/'].map((entry) => `${APP}${entry}`),
  ...['presentation_contract.h', 'presentation_wire_codec.', 'vst3/'].map((entry) => `${SHARED}/${entry}`),
  'dsp/',
  ...PRODUCTS.flatMap((plugin) => ['resources/', 'src/processor/', 'src/parameters/', 'src/preset/', 'src/update/', 'src/engine/',
    'src/plugin_ids.h', 'tests/data/', 'images/', 'MANUAL.md', 'CHANGELOG.md', 'version.json'].map((entry) => `plugins/${plugin}/${entry}`)),
];
function frozenProblems(diff, commits) {
  if (diff.length === 0) return ['the phase changed no file'];
  return diff.filter(({ file }) => isUnder(file, FROZEN) && !(file.startsWith(APP) && isOnlyAnotherPhases(file, commits)))
    .map(({ file }) => `the phase changes ${file}`);
}

const LISTINGS = PRODUCTS.map((plugin) => `plugins/${plugin}/tests/data/presentation-schema.r1.txt`);
const isListing = (file) => /^presentation-schema\.r\d+\.txt$/.test(baseName(file));
const listingProblems = (names, diff) => [
  ...LISTINGS.filter((file) => !names.includes(file)).map((file) => `${file} is gone`),
  ...names.filter((file) => isListing(file) && !LISTINGS.includes(file)).map((file) => `${file} is surplus`),
  ...diff.filter(({ file }) => isListing(file)).map(({ status, file }) => `the phase changes ${file} (${status})`),
];

// Rule 1 of tasks.md, "Only these paths change".
const ALLOWED = [
  /^plugins\/shared\/(?:CMakeLists\.txt|tests\/CMakeLists\.txt|src\/presentation\/helper\/[^/]+)$/,
  /^plugins\/shared\/tests\/(?:test_presentation_helper\w*|presentation_helper_editor)\.(?:h|cpp)$/,
  /^plugins\/(?:profundum|seraphis)\/(?:CMakeLists\.txt|CLAUDE\.md|tests\/CMakeLists\.txt|tests\/unit\/presentation\/[^/]+)$/,
  /^plugins\/(?:profundum|seraphis)\/src\/(?:controller\/controller\.(?:h|cpp)|(?:controller|ui)\/presentation_\w+\.(?:h|cpp))$/,
  /^plugins\/seraphis\/tests\/unit\/controller\/custom_view_test\.cpp$/,
  /^tests\/test_helpers\/(?:presentation_conformance_\w+|presentation_frame_walker)\.h$/,
  /^apps\/krate-demo\/fixture-plugin\/(?:src\/(?:fixture_ids\.h|fixture_provider\.(?:h|cpp)|fixture_controller\.cpp)|resources\/(?:probe\/)?editor\.uidesc|tests\/[^/]+)$/,
  /^apps\/krate-demo\/host\/tests\/(?:presentation|settings)_test\.cpp$/,
  /^apps\/krate-demo\/tests\/(?:host-real\/metadata-fixture|unit\/(?:authoring-presentation|catalog-complete|reference-files))\.test\.ts$/,
  /^apps\/krate-demo\/tests\/fixtures\/demo-files\/fixture-reference\/(?:README\.md|plugin-metadata\.json)$/,
  /^tools\/(?:lint-plugin-presentation(?:-baseline\.json|\.js)|lint-demo-plugin-names\.js|lint-odr\.js|hooks\/guard-ci-gates\.js)$/,
  /^\.github\/workflows\/(?:ci|demo-ci)\.yml$/,
  /^specs\/krate-demo\/contracts\/presentation-(?:api|implementers-guide)\.md$/,
  /^specs\/krate-demo-phase17\//,
  /^CLAUDE\.md$/,
];
// Whoever changes one of these works for this phase, so the commit must say so (rule 3 of tasks.md's preconditions).
const NEEDS_SUBJECT = [`${HELPER}/`, `${EVIDENCE}/`, `${TEST_HELPERS}/presentation_`];

// The files that start.md names as uncommitted before the phase began; an entry that ends with "/" is a folder.
const listedAtStart = (record) => [...section(record, /^## Uncommitted files/m, /^## /m).matchAll(/`([^`\s]+)`/g)].map((m) => m[1]);

function scopeProblems(diff, commits, atStart) {
  if (diff.length === 0) return ['the phase changed no file'];
  return [
    ...diff.filter(({ file }) => !ALLOWED.some((allowed) => allowed.test(file)) && !isUnder(file, atStart) && !isOnlyAnotherPhases(file, commits))
      .map(({ file }) => `outside rule 1: ${file}`),
    ...commits.filter(({ subject }) => !new RegExp(`\\bphase ${PHASE}\\b`, 'i').test(subject)).flatMap(({ id, subject, changes }) => changes
      .filter(({ file }) => NEEDS_SUBJECT.some((prefix) => file.startsWith(prefix)))
      .map(({ file }) => `${id} "${subject}" changes ${file} and does not name phase ${PHASE}`)),
  ];
}

// ---- Rules 9 and 10: documents and records (SC-022, SC-006) ---------------------------------------------------------------

// The text from the line that matches `from` to the next one after it that matches `to`.
function section(text, from, to) {
  const start = text.search(from);
  if (start < 0) return '';
  const body = text.indexOf('\n', start) + 1;
  const end = text.slice(body).search(to);
  return text.slice(start, end < 0 ? undefined : body + end);
}
const missing = (text, demands) => demands.filter((demand) => (typeof demand === 'string'
  ? !text.includes(demand) : !demand.test(text))).map((demand) => `lacks ${demand}`);

const SDK_DEMANDS = [/presentation\/helper|krate_presentation_helper/, /checkPresentationConformance|presentation_conformance_probe\.h/, 'lint-plugin-presentation.js'];
const pluginDocumentProblems = (text) => missing(flat(section(text, /^## .*Presentation API/m, /^## /m)),
  [...SDK_DEMANDS, `${EVIDENCE}/test-profile.mjs`]).map((problem) => `the presentation section ${problem}`);
const rootDocumentProblems = (text) => missing(flat(text), [...SDK_DEMANDS, 'presentation-implementers-guide.md']);

// What FR-048, PD5 and SC-009 demand: [name, a text that says it, what one paragraph, list item or table row must hold].
const DEMANDED_STATEMENTS = [
  ['§14.6 item 10', 'Add. §14.6 item 10 closes with this phase: versioning, errors and lifecycle in the contract and the guide, conformance tests in the probe.',
    /item 10\b/i, /\bclose[sd]?\b/i, /version/i, /error/i, /lifecycle/i, /conformance/i, /\bprobe\b/i],
  ['D9', 'D9 is confirmed.', /\bD9\b/, /confirm/i],
  ['scroll_to', '`scroll_to` on a product plugin is still open until Phase 19 or 20.', /scroll_to/, /open/i, /Phase 19/, /\b20\b/],
  ['PD5', 'PD5: the guarded change in Profundum\'s `didOpen` and `willClose`.', /\bPD5\b/, /guarded/i, /Profundum/],
];
// Paragraphs, list items at the margin and table rows, without headings, list marks and line breaks.
const blocksOf = (text) => text.split(/\n[ \t]*\n|\n(?=- |\d+\. |#|\|)/).map((block) => flat(block).replace(/^(?:- |\d+\. )/, ''))
  .filter((block) => block !== '' && !block.startsWith('#'));

// `count`: the result of lineCount(). Its table stands in the statements, and a figure above its target has a reason for
// each file behind it.
function statementProblems(statements, { table, plugins, helper, needsReason }) {
  const blocks = blocksOf(statements);
  const behind = [
    ...PRODUCTS.filter((plugin) => needsReason.includes(plugin) || needsReason.includes('total')).flatMap((plugin) => Object.keys(plugins[plugin].restFiles)),
    ...(needsReason.includes('total') ? Object.keys(helper.files) : []),
  ];
  return [
    ...DEMANDED_STATEMENTS.filter(([, , ...demands]) => !blocks.some((block) => missing(block, demands).length === 0)).map(([name]) => `no statement on ${name}`),
    ...blocksOf(table).filter((row) => !blocks.includes(row)).map((row) => `the table of line-count.mjs lacks the row ${row}`),
    ...behind.filter((file) => !blocks.some((block) => block.includes(baseName(file)) && block.length > file.length + 20))
      .map((file) => `no reason for the lines of ${file}`),
  ];
}

function complianceProblems(compliance, statements) {
  const blocks = blocksOf(statements);
  if (blocks.length === 0) return ['no statement to look for'];
  return blocks.filter((block) => !flat(compliance).includes(block)).map((block) => `compliance.md does not hold "${block}"`);
}

// The output of `<exe> --list-tests`, one part per executable: Set of case names.
const casesOf = (record) => new Set([...record.matchAll(/^ {2}(\S+)\s*$/gm)].map((m) => m[1]));
function caseProblems(before, after, edits) {
  const [old, now] = [casesOf(before), casesOf(after)];
  if (old.size === 0) return ['cases-before.txt names no case'];
  if (now.size === 0) return ['cases-after.txt names no case'];
  return [...old].filter((name) => !now.has(name) && !new RegExp(`\\b${name}\\b`).test(edits))
    .map((name) => `${name} is gone and test-edits.md does not name it`);
}

// Lane -> what its entry in lanes.md must hold (T143's table).
const LANES = {
  O17: [/\b010\b/, /\b024\b/, /\b025\b/, /\b028\b/, 'off-tree.mjs', 'records/lane-o17/'],
  S17: [/\b005\b/, /\b006\b/, /\b012\b/, 'vocabulary.mjs', 'records/suites/', 'records/vocabulary.json'],
  A17: [/\b016\b/, 'lane-a17-asan.mjs', 'records/lane-a17/'],
  B17: [/\b029\b/, 'lane-b17-build.mjs', 'records/lane-b17/'],
  W17: [/\b030\b/, /\b033\b/, 'lane-w17.mjs', 'records/lane-w17/', '--restore'],
  CI: [/\b031\b/, 'demo-ci.yml', 'ci.yml'],
};
const laneProblems = (text) => Object.entries(LANES).flatMap(([lane, demands]) => {
  const entry = section(text, new RegExp(`^##+ .*\\b${lane}\\b`, 'm'), /^##? /m);
  return entry === '' ? [`${lane}: no entry`] : missing(flat(entry), demands).map((problem) => `${lane}: its entry ${problem}`);
});

// ---- What the tests share ----------------------------------------------------------------------------------------------------

const reports = (problems, pattern) => assert.ok(problems.some((p) => pattern.test(p)), `not reported: ${pattern}\n${problems.join('\n')}`);
const clean = (problems) => assert.deepEqual(problems, []);
const file = (name, text) => [{ file: name, text }];

const helperSources = once(() => filesUnder(HELPER));
const sourcesOf = Object.fromEntries(PRODUCTS.map((plugin) => [plugin, once(() => filesUnder(`plugins/${plugin}/src`))]));
const productSources = () => PRODUCTS.flatMap((plugin) => sourcesOf[plugin]());
const probeFiles = () => filesWhere((name) => name.startsWith(`${TEST_HELPERS}/presentation_conformance_`) || name === `${TEST_HELPERS}/presentation_frame_walker.h`);
const pluginNames = () => [...new Set(phaseFileNames().map((name) => /^plugins\/([^/]+)\//.exec(name)?.[1]))]
  .filter((name) => name !== undefined && name !== 'shared');

const listingTexts = once(() => phaseFileNames().filter((name) => /^plugins\/[^/]+\/tests\/data\/presentation-schema\.r\d+\.txt$/.test(name)).map(readFile));
const listedIds = () => listingTexts().flatMap((text) => [...text.matchAll(/^\[([\w.]+)\]$/gm)].map((m) => m[1]));
const tabLabels = () => listingTexts().flatMap((text) => [...text.matchAll(/^type tab\nlabel (.+)$/gm)].map((m) => m[1]));
// The string constants of the fixture's provider that have the form of an identifier; its element table uses them.
const fixtureIds = () => literalsOf(section(readFile(`${FIXTURE}/src/fixture_provider.cpp`), /^/, /^constexpr std::array kElements/m))
  .filter((literal) => /^(?:main|controls|about|probe)(?:\.\w+)+$/.test(literal));

const lineCount = once(async () => {
  let output = '';
  const ref = closingCommit() === null ? [] : ['--ref', closingCommit()];
  const exitCode = await runLineCount([...ref, '--base', phaseBase()], { write: (part) => { output += part; } });
  const [json, table] = output.split('\n\n');
  return { exitCode, output, table, ...JSON.parse(json) };
});

// ---- The tests ---------------------------------------------------------------------------------------------------------------

test('1. CMake: the helper only inside the option; host, transport and fixture core do not link it (SC-002)', () => {
  const tree = (more = '', helper = `if(${OPTION})\n  add_library(${HELPER_TARGET} STATIC src/presentation/helper/a.cpp)\n`
    + `  target_link_libraries(${HELPER_TARGET} PUBLIC krate_presentation_vst3)\nendif()\n`) => file('CMakeLists.txt', `
add_executable(krate_demo_host a.cpp)
target_link_libraries(krate_demo_host PRIVATE host_core krate_presentation_vst3)  # not ${HELPER_TARGET}
add_library(krate_presentation_vst3 STATIC b.cpp)
function(krate_demo_fixture_core target)
  add_library(\${target} STATIC c.cpp)
  target_link_libraries(\${target} PUBLIC sdk)
endfunction()
krate_demo_fixture_core(krate_demo_fixture_core)
add_library(profundum_core STATIC p.cpp)
add_library(seraphis_core STATIC s.cpp)
add_executable(shared_tests t.cpp)
${helper}if(${OPTION})
  target_link_libraries(profundum_core PUBLIC ${HELPER_TARGET})
  target_link_libraries(seraphis_core PUBLIC ${HELPER_TARGET})
  target_link_libraries(shared_tests PRIVATE ${HELPER_TARGET})
endif()
${more}`);
  const linkedBy = (target) => tree(`if(${OPTION})\n  target_link_libraries(${target} PRIVATE ${HELPER_TARGET})\nendif()\n`);
  clean(cmakeProblems(tree()));
  reports(cmakeProblems([]), /krate_presentation_helper is defined 0 times/);
  reports(cmakeProblems(tree('', `add_library(${HELPER_TARGET} STATIC a.cpp)\n`)), /add_library.*outside if/);
  reports(cmakeProblems(tree('', `if(${OPTION})\nelse()\n  add_library(${HELPER_TARGET} STATIC a.cpp)\nendif()\n`)), /outside if/);
  reports(cmakeProblems(tree('target_sources(x PRIVATE src/presentation/helper/a.cpp)\n')), /target_sources\(x .*outside if/);
  reports(cmakeProblems(linkedBy('krate_demo_host')), /^krate_demo_host links the helper/);
  reports(cmakeProblems(linkedBy('host_core')), /krate_demo_host -> host_core -> krate_presentation_helper/);
  reports(cmakeProblems(linkedBy('krate_presentation_vst3')), /^krate_presentation_vst3 links the helper/);
  reports(cmakeProblems(linkedBy('krate_demo_fixture_core')), /^krate_demo_fixture_core links the helper/);
  const inFunction = tree()[0].text.replace('PUBLIC sdk', `PUBLIC sdk ${HELPER_TARGET}`);
  reports(cmakeProblems(file('CMakeLists.txt', inFunction)), /^krate_demo_fixture_core links the helper/);
  reports(cmakeProblems(linkedBy('gradus_core')), /gradus_core names the helper/);

  clean(cmakeProblems(filesWhere((name) => /(?:^|\/)CMakeLists\.txt$|\.cmake$/.test(name) && !name.startsWith('extern/'))));
});

test('2a. the helper: the option\'s token nowhere, comments included (SC-004, FR-003)', () => {
  reports(optionTokenProblems([]), /no file/);
  reports(optionTokenProblems(file('a.h', `// only with ${OPTION}\n`)), /holds KRATE_PRESENTATION_API/);
  clean(optionTokenProblems(helperSources()));
});

test('2b. the helper: no Win32, no showTooltip, no parameter edit (SC-004, FR-008, FR-010)', () => {
  reports(win32Problems([]), /no file/);
  reports(win32Problems(file('a.cpp', '#include <Windows.h>\n')), /Win32 header Windows\.h/);
  reports(win32Problems(file('a.cpp', '#include "vstgui/lib/platform/win32/win32frame.h"\n')), /Win32 header/);
  reports(win32Problems(file('a.cpp', 'void f(HWND window);\n')), /names HWND/);
  reports(forbiddenCallProblems([]), /no file/);
  for (const name of ['showTooltip', 'beginEdit', 'performEdit', 'endEdit', 'setParamNormalized']) {
    reports(forbiddenCallProblems(file('a.cpp', `x->${name}(1);\n`)), new RegExp(`names ${name}`));
  }
  clean([...win32Problems(file('a.cpp', 'f("HWND");  // HWND\n')), ...forbiddenCallProblems(file('a.cpp', '// beginEdit\npresentTooltip(1);\n'))]);

  clean([...win32Problems(helperSources()), ...forbiddenCallProblems(helperSources())]);
});

test('2c. the helper: exactly two classes derived from a VSTGUI view (SC-004)', () => {
  const both = HELPER_VIEWS.map((name) => `class ${name} final : public VSTGUI::CView {};\n`).join('');
  reports(helperViewProblems([]), /no view class PresentationHighlightView/);
  reports(helperViewProblems(file('a.h', both.split('\n')[0])), /no view class PresentationTooltipView/);
  reports(helperViewProblems(file('a.h', `${both}struct Third : VSTGUI::CViewContainer {};\n`)), /one more view class Third/);
  reports(helperViewProblems(file('a.h', `${both}class Knob\n    : public Other, public Krate::Plugins::ArcKnob {};\n`)), /one more view class Knob/);
  clean(helperViewProblems(file('a.h', `${both}enum class Kind : int {};\nclass M : public VSTGUI::OptionMenuListenerAdapter {};\n`)));

  clean(helperViewProblems(helperSources()));
});

test('2d. the helper: no plugin\'s name, no listed identifier, no page or tab constant (SC-004, FR-006)', () => {
  const ids = new Set(['drawer', 'page.main']);
  reports(identifierProblems([], ids), /no file/);
  reports(identifierProblems(file('a.cpp', ''), new Set()), /no identifier/);
  reports(identifierProblems(file('a.cpp', 'f("drawer");\n'), ids), /identifier drawer/);
  reports(identifierProblems(file('a.cpp', 'f("go to page.main.");\n'), ids), /identifier page\.main/);
  reports(identifierProblems(file('a.cpp', 'f(R"({"id":"page.main"})");\n'), ids), /identifier page\.main/);
  clean(identifierProblems(file('a.cpp', '// "drawer"\nf("the drawer", "page.main.x");\n'), ids));

  const known = (text) => pluginKnowledgeProblems(file('a.cpp', text), ['profundum'], ['Cloud']);
  reports(pluginKnowledgeProblems([], ['profundum'], ['Cloud']), /no file/);
  reports(pluginKnowledgeProblems(file('a.cpp', ''), [], []), /no name/);
  reports(known('using namespace Profundum;\n'), /plugin profundum/);
  reports(known('constexpr int kMainPage = 0;\n'), /constant kMainPage/);
  reports(known('constexpr int kTabCount = 7;\n'), /constant kTabCount/);
  reports(known('f("Cloud");\n'), /tab label "Cloud"/);
  clean(known('// as in Profundum\nconstexpr int kTableSize = 1;\nf("Cloudy");\n'));

  assert.ok(listedIds().length > 200, 'the listings hold too few identifiers');
  clean([...identifierProblems(helperSources(), new Set(listedIds())), ...pluginKnowledgeProblems(helperSources(), pluginNames(), tabLabels())]);
});

test('3a. no processor, engine or DSP source includes a presentation header (SC-004, FR-003)', () => {
  reports(audioIncludeProblems([]), /no file/);
  reports(audioIncludeProblems(file('processor.cpp', '#include "presentation/helper/presentation_service.h"\n')), /presentation_service\.h/);
  reports(audioIncludeProblems(file('a.h', '#  include <presentation/presentation_contract.h>\n')), /contract\.h/);
  reports(audioIncludeProblems(file('a.h', '#include "../controller/presentation_schema.h"\n')), /presentation_schema\.h/);
  clean(audioIncludeProblems(file('a.h', '// #include "presentation/x.h"\n#include <vector>\n')));

  const isAudio = (name) => CPP.test(name) && (/^plugins\/[^/]+\/src\/(?:processor|engine)\//.test(name) || name.startsWith('dsp/'));
  const sources = filesWhere(isAudio);
  for (const part of ['/src/processor/', '/src/engine/', 'dsp/include/']) assert.ok(sources.some(({ file: name }) => name.includes(part)), `no file in ${part}`);
  clean(audioIncludeProblems(sources));
});

test('3b. nothing in the helper or a plugin sets a test seam or calls a function made for tests (SC-004, FR-011)', () => {
  const declared = [
    { file: 'p.h', text: 'void raiseSchemaGeneration();\nvoid rebindRows(int rows);\n' },
    { file: 'p.cpp', text: 'void P::raiseSchemaGeneration() {}\nvoid E::rebindRows(int rows) {}\n' },
    { file: 'presentation_test_seams.cpp', text: 'void PresentationLockProbe::clearProbe() {}\n' },
  ];
  const check = (text) => seamProblems([...declared, { file: 'q.cpp', text: `#include "ui/presentation_adapter.h"\n${text}` }]);
  reports(seamProblems([]), /no file/);
  reports(seamProblems(declared.slice(0, 1)), /raiseSchemaGeneration: 0 definitions/);
  for (const text of ['seams_.clock = now;', 'seams->holdPanels = true;', 'service.seams_ = {};', 'PresentationTestSeams seams{.holdPanels = true};']) {
    reports(check(`${text}\n`), /q\.cpp: sets a test seam/);
  }
  for (const text of ['PresentationLockProbe::stats();', 'if (PresentationUiThreadCheck::violations() > 0) {}', 'ScopedExpectedUiThreadViolation expected;',
    'PresentationTestAccess::seams(c);']) {
    reports(check(`${text}\n`), /q\.cpp: uses the test function/);
  }
  reports(check('provider_->raiseSchemaGeneration();\n'), /q\.cpp: calls raiseSchemaGeneration/);
  reports(check('editor_->rebindRows(rows);\n'), /q\.cpp: calls rebindRows/);
  clean(seamProblems([...declared, { file: 'processor.cpp', text: 'info.clock = 1;\n' }]));
  clean(check('// seams_.clock = now\nauto t = seams_->clock ? seams_->clock() : now();\nif (seams_->holdPanels == true) {}\nPresentationUiThreadCheck::note();\nfriend struct PresentationTestAccess;\n'));

  clean(seamProblems([...helperSources(), ...productSources()]));
});

test('3c. the source files that moved to the helper are gone from both plugins (SC-004, FR-012)', () => {
  reports(deletedFileProblems([], ['a']), /no file/);
  reports(deletedFileProblems(['src/ui/presentation_editor.h'], ['src/ui/presentation_editor']), /presentation_editor\.h is still there/);
  clean(deletedFileProblems(['src/ui/presentation_editor_adapter.h'], ['src/ui/presentation_editor']));

  clean(PRODUCTS.flatMap((plugin) => deletedFileProblems(sourcesOf[plugin]().map((source) => source.file),
    DELETED_SOURCES.map((stem) => `plugins/${plugin}/src/${stem}`))));
});

test('3d. the old check files are gone from both plugins (SC-004, FR-019; red until T131)', () => {
  const stemOf = (plugin) => `${presentationTestsOf(plugin)}/presentation_conformance_checks`;
  reports(deletedFileProblems([`${stemOf('seraphis')}.cpp`], [stemOf('seraphis')]), /checks\.cpp is still there/);

  const names = phaseFileNames().filter((name) => PRODUCTS.some((plugin) => name.startsWith(`${presentationTestsOf(plugin)}/`)));
  clean(deletedFileProblems(names, PRODUCTS.map(stemOf)));
});

test('3e. no view class in a .cpp or a presentation file, no Win32 in the plugins (SC-004, FR-055)', () => {
  const view = 'class Hidden final : public VSTGUI::CView {};\n';
  reports(rosterProblems([]), /no file/);
  reports(rosterProblems(file('src/ui/panel.cpp', view)), /view class Hidden/);
  reports(rosterProblems(file('src/controller/presentation_schema.h', view)), /view class Hidden/);
  reports(rosterProblems(file('src/ui/presentation_adapter.cpp', 'struct Knob : Krate::Plugins::ArcKnob {};\n')), /view class Knob/);
  clean(rosterProblems([{ file: 'src/ui/a_view.h', text: view }, { file: 'src/ui/presentation_adapter.h', text: 'class A final : public EditorAdapter {};\n' }]));
  reports(win32Problems(file('src/controller/controller.cpp', `#if ${OPTION}\nvoid f(HWND window);\n#endif\n`)), /names HWND/);

  for (const plugin of PRODUCTS) assert.ok(sourcesOf[plugin]().some(({ text }) => text.includes(OPTION)), `no guarded file in ${plugin}`);
  clean([...rosterProblems(productSources()), ...win32Problems(productSources())]);
});

test('4. tests of this phase: no shown window, no input; only the session creates a controller or an editor (SC-004, FR-055)', () => {
  reports(inputProblems([]), /no file/);
  for (const name of ['ShowWindow', 'SendInput', 'mouse_event', 'keybd_event']) {
    reports(inputProblems(file('a_test.cpp', `${name}(1);\n`)), new RegExp(`uses ${name}`));
  }
  clean(inputProblems(file('a_test.cpp', 'f("SendInput");  // SendInput\n')));

  const session = { file: 'presentation_session.cpp', text: 'c = owned(new ::Seraphis::Controller());\n' };
  reports(sessionProblems([]), /no file/);
  reports(sessionProblems(file('presentation_session.cpp', '\n')), /no creation found/);
  for (const text of ['auto c = owned(new ::Seraphis::Controller());', 'Seraphis::Controller c;', 'std::make_unique<Profundum::Controller>();',
    'auto* e = new Krate::Plugins::KrateVST3Editor(c, a, b);', 'c->createView("editor");', 'ConnectedPair pair;']) {
    reports(sessionProblems([session, { file: 'b_test.cpp', text }]), /b_test\.cpp: creates/);
  }
  clean(sessionProblems([session, { file: 'b_test.cpp', text: 'void f(::Seraphis::Controller& c);  // new Controller()\n' }]));

  const changed = new Set(phaseChanges().filter(({ status, file: name }) => status !== 'D' && /(?:^|\/)tests\//.test(name) && CPP.test(name)).map((change) => change.file));
  for (const dir of ['plugins/shared/tests/', 'plugins/profundum/tests/', 'plugins/seraphis/tests/', FIXTURE_TESTS, TEST_HELPERS]) {
    assert.ok([...changed].some((name) => name.startsWith(dir)), `no changed test file in ${dir}`);
  }
  clean([...inputProblems(filesWhere((name) => changed.has(name))), ...PRODUCTS.flatMap((plugin) => sessionProblems(filesUnder(presentationTestsOf(plugin))))]);
});

test('5a. the probe and the walker know no plugin, no helper and no fixture (SC-015, plan 7.7 rule 1)', () => {
  reports(probeIncludeProblems([]), /no file/);
  for (const include of ['presentation/helper/presentation_element_table.h', 'fixture_ids.h', 'plugin_ids.h', '../../plugins/seraphis/src/plugin_ids.h',
    'controller/presentation_schema.h']) {
    reports(probeIncludeProblems(file('a.h', `#include "${include}"\n`)), /includes /);
  }
  clean(probeIncludeProblems(file('a.h', '#include <vector>\n#include "presentation_conformance_run.h"\n#include "vstgui/lib/cframe.h"\n#include "presentation/presentation_contract.h"\n')));
  reports(identifierProblems(file('a.h', 'pick("main.about_tab");\n'), new Set(['main.about_tab'])), /identifier main\.about_tab/);

  assert.ok(fixtureIds().length >= 9, `the fixture's table gives ${fixtureIds().length} identifiers`);
  const files = probeFiles();
  assert.equal(files.length, 10, 'the probe has nine files, and the walker is one');
  clean([...probeIncludeProblems(files), ...identifierProblems(files, new Set([...listedIds(), ...fixtureIds()]))]);
});

test('5b. the fixture\'s short list is independent, and every walk of the fixture uses it (SC-036, plan 7.7 rule 2)', () => {
  reports(frameListProblems([]), /no file/);
  reports(frameListProblems(file('a.h', '#include "fixture_ids.h"\n')), /includes fixture_ids\.h/);
  for (const text of ['for (auto& e : kElements) {}', 'FixtureTestAccess::views(c);', 'IPresentationTransport* t;', 'ask("get_presentation_schema");']) {
    reports(frameListProblems(file('a.h', `${text}\n`)), /names /);
  }
  clean(frameListProblems(file('a.h', '// not kElements\n#include "presentation_frame_walker.h"\n')));

  reports(fixtureWalkProblems(file('a.cpp', 'int x;\n')), /no call/);
  reports(fixtureWalkProblems(file('a.cpp', 'walkFrame(frame(), listFromTable());\n')), /another list/);
  reports(fixtureWalkProblems(file('a.cpp', 'auto list = listFromTable();\nwalkFrame(frame(), list);\n')), /another list/);
  clean(fixtureWalkProblems(file('a.cpp', 'walkFrame(frame(), fixtureFrameList());\nauto list = fixtureFrameList();\nlist.pop_back();\nwalkFrame(f, list);\n')));

  clean([...frameListProblems(filesWhere((name) => name === `${FIXTURE_TESTS}/fixture_frame_list.h`)), ...fixtureWalkProblems(filesUnder(FIXTURE_TESTS))]);
});

test('5c. the oracles ask neither the table nor the helper\'s bindings (SC-034, plan 7.7 rule 3)', () => {
  const header = '[[nodiscard]] bool isDrawer(const VSTGUI::CView& view);\n';
  const check = (text) => oracleProblems(file('presentation_oracle.cpp', text), header);
  reports(oracleProblems([], header), /no file/);
  reports(oracleProblems(file('a.h', ''), ''), /no class test/);
  for (const include of ['controller/presentation_schema.h', 'presentation/helper/presentation_bindings.h', 'presentation/helper/presentation_editor.h',
    'presentation/helper/presentation_provider.h', 'presentation/helper/presentation_service.h']) {
    reports(check(`#include "${include}"\n`), /includes /);
  }
  for (const name of [...ORACLE_NAMES, 'isDrawer']) reports(check(`auto x = ${name}(view);\n`), new RegExp(`names ${name}`));
  clean(check('// isDrawer\n#include "presentation/helper/presentation_overlays.h"\nbool isOutsideDrawer(int element);\n'));

  clean(PRODUCTS.flatMap((plugin) => oracleProblems(
    filesUnder(presentationTestsOf(plugin), /^presentation_oracle\.(?:h|cpp)$/), readFile(`plugins/${plugin}/src/controller/presentation_schema.h`))));
});

test('5d. the products\' walkEditor hook only calls walkLiveEditor (plan 7.7 rule 3, PD11)', () => {
  const check = (text) => walkHookProblems(file('a.cpp', text));
  reports(walkHookProblems([]), /no file/);
  reports(check('int x;\n'), /sets no walkEditor hook/);
  reports(check('hooks.walkEditor = [&s] { auto walk = walkLiveEditor(s.frame()); walk.views.clear(); return walk; };\n'), /does more/);
  reports(check('hooks.walkEditor = [&s] { return walkFrame(s.frame(), listOf(presentationTable())); };\n'), /does more/);
  reports(check('hooks.walkEditor = walkOfTable;\n'), /is no lambda/);
  clean(check('hooks.walkEditor = [&s]() -> FrameWalk { return walkLiveEditor(*s.editor()->getFrame()); };\n'));
  clean(check('Hooks h{.walkEditor = [&s] { return Test::walkLiveEditor(s.frame()); }};\n'));

  const files = filesWhere((name) => PRODUCTS.some((plugin) => name === `${presentationTestsOf(plugin)}/presentation_conformance_test.cpp`));
  assert.equal(files.length, 2);
  clean(walkHookProblems(files));
});

test('5e. one set of view keys: no own key type and no matching in a plugin; tables and oracles use the helper\'s (SC-034, plan 7.7 rule 4)', () => {
  const inPresentation = (text) => keyTypeProblems(file('src/controller/presentation_schema.h', text));
  reports(keyTypeProblems([]), /no file/);
  reports(inPresentation('ViewKeyKind kind;\n'), /names ViewKeyKind/);
  reports(inPresentation('enum class ViewClass : int { Knob };\n'), /ViewClass/);
  reports(inPresentation('struct RowKey {\n  int tag;\n};\n'), /declares its own RowKey/);
  reports(inPresentation('struct DrawerPlace { int page; };\n'), /declares its own DrawerPlace/);
  reports(inPresentation('using RowKey = std::pair<int, int>;\n'), /declares its own RowKey/);
  reports(keyTypeProblems(file('src/ui/panel.h', 'struct ViewKey { int tag; };\n')), /declares its own ViewKey/);
  clean(inPresentation('using Presentation::ViewKey;\nstruct TablePlace {\n  int parent;\n  Presentation::EnclosingPlace inside;\n};\n'));

  reports(matchingProblems([]), /no file/);
  reports(matchingProblems(file('a.cpp', 'bool fits(const ViewKey& key,\n          const VSTGUI::CView& view) {}\n')), /fits takes a key and a view/);
  reports(matchingProblems(file('a.cpp', 'CView* findIn(CFrame& frame, std::span<const ElementRow> rows);\n')), /findIn takes/);
  clean(matchingProblems(file('a.cpp', 'bool isKnob(const CView& view);\nconstexpr ElementRow row(const ViewKey& key, int segment);\n')));

  reports(keyWordProblems([]), /no file/);
  reports(keyWordProblems(file('a.cpp', 'EnclosingPlace place;\n')), /does not use ViewKey/);
  reports(keyWordProblems(file('a.cpp', 'ViewKey key;\n')), /does not use EnclosingPlace/);
  clean(keyWordProblems(file('a.cpp', 'ViewKey key{.inside = {}};\n')));

  const oraclesOf = (plugin) => filesUnder(presentationTestsOf(plugin), /^presentation_oracle\.(?:h|cpp)$/);
  const users = PRODUCTS.flatMap((plugin) => [
    ...sourcesOf[plugin]().filter(({ file: name }) => baseName(name) === 'presentation_schema.cpp'),
    { file: `the oracle of ${plugin}`, text: oraclesOf(plugin).map(({ text }) => text).join('\n') },
  ]);
  assert.equal(users.length, 4);
  clean([
    ...keyTypeProblems([...productSources(), ...PRODUCTS.flatMap(oraclesOf)]),
    ...matchingProblems(productSources()),
    ...keyWordProblems(users),
  ]);
});

test('6. the probe: no assertion on a duration, no sleep, one wall-clock value (SC-017, FR-037)', () => {
  const guard = 'std::chrono::milliseconds hangGuard{10\'000};\n';
  const check = (text) => timeProblems(file('a.h', guard + text));
  reports(timeProblems([]), /no file/);
  reports(timeProblems(file('a.h', 'int x;\n')), /not the one wall-clock value: none/);
  for (const text of ['std::this_thread::sleep_for(d);', 'cv.wait_for(lock, d);', 'Sleep(5);']) reports(check(`${text}\n`), /uses /);
  reports(check('const auto start = std::chrono::steady_clock::now();\n'), /reads the clock/);
  reports(check('const auto d = std::chrono::steady_clock::now() - start;\n'), /reads the clock/);
  reports(check('auto t = std::chrono::system_clock::now();\n'), /uses system_clock/);
  reports(check('recorder.expect("a", id, std::chrono::steady_clock::now() < deadline, "late");\n'), /asserts a measured duration/);
  reports(check('CHECK(elapsed < limit);\n'), /asserts a measured duration/);
  reports(check('constexpr std::chrono::seconds kOther{5};\n'), /not the one wall-clock value: .*kOther/);
  reports(check('wait(500ms);\n'), /not the one wall-clock value: .*500ms/);
  reports(check('wait(std::chrono::milliseconds(kShortMs));\n'), /kShortMs outside the clock hook/);
  clean(check('const auto deadline = std::chrono::steady_clock::now() + hooks_->hangGuard;\nwhile (!done && std::chrono::steady_clock::now() < deadline) { tick(); }\n'
    + 'hook("advanceClock", h.advanceClock)(std::chrono::milliseconds{kShortMs + 1});\nstd::function<void(std::chrono::milliseconds)> advanceClock;\nrequest.timeoutMs = 1000;\n'));

  clean(timeProblems(probeFiles()));
});

test('7a. with the option OFF the text of every plugin source is the phase base\'s (SC-026, FR-052)', () => {
  const check = (before, now) => offTextProblems([{ file: 'a.h', before, now }]);
  const guarded = `int a;\n#if ${OPTION}\nint b;\n#if X\nint c;\n#else\nint d;\n#endif\n#else\nint e;\n#endif\n`;
  reports(offTextProblems([]), /no file/);
  reports(check('int a;\n', null), /differs/);
  reports(check(null, 'int a;\n'), /differs/);
  reports(check('int a;\n', 'int a;\nint b;\n'), /differs/);
  reports(check('int a;\n', guarded), /differs/);
  reports(check('int a;\n', `int a;\n#ifdef ${OPTION}\nint b;\n#endif\n`), /differs/);
  reports(check('int a;\n', `int a;\n#if ${OPTION}\n#elif X\nint b;\n#endif\n`), /differs/);
  reports(check('f("a b");\n', 'f("a  b");\n'), /differs/);
  reports(check('int a;\n', 'inta;\n'), /differs/);
  clean(check('int a; int e;\n', guarded));
  clean(check(`// old\n#if ${OPTION}\nint a;\n#endif\n`, null));
  clean(check(null, `// new\n#pragma once\n#if ${OPTION}\nint a;\n#endif\n`));
  assert.deepEqual(compiledOnlyWithOption(`add_library(x src/a.cpp src/b.cpp)\nif(${OPTION})\n  target_sources(x PRIVATE src/b.cpp src/c.cpp src/c.h)\nendif()\n`),
    ['src/c.cpp']);

  const base = phaseBase();
  const problems = [];
  for (const plugin of PRODUCTS) {
    const dir = `plugins/${plugin}/src/`;
    const cmake = `plugins/${plugin}/CMakeLists.txt`;
    const [skipBefore, skipNow] = [textAt(base, cmake), readFile(cmake)]
      .map((text) => compiledOnlyWithOption(text).map((source) => `plugins/${plugin}/${source}`));
    const old = lines(git('ls-tree', '-r', '--name-only', base, '--', dir)).filter((name) => CPP.test(name));
    const changed = new Set(phaseChanges().map((change) => change.file));
    assert.ok(changed.has(`${dir}controller/controller.cpp`), `${plugin}: controller.cpp is not in the diff`);
    const now = new Map(sourcesOf[plugin]().map((source) => [source.file, source.text]));
    problems.push(...offTextProblems([...new Set([...old, ...now.keys()])].filter((name) => changed.has(name)).map((name) => ({
      file: name,
      before: old.includes(name) && !skipBefore.includes(name) ? textAt(base, name) : null,
      now: skipNow.includes(name) ? null : now.get(name) ?? null,
    }))));
  }
  clean(problems);
});

test('7b. the list of SC-026 has no diff, and neither have the two listings (SC-026, SC-007, PD9)', () => {
  const change = (name, status = 'M') => [{ status, file: name }];
  const commit = (subject, name) => [{ id: 'abc', subject, changes: change(name) }];
  reports(frozenProblems([], []), /changed no file/);
  for (const name of [`${APP}src/a.ts`, `${APP}contracts/a.json`, `${SHARED}/presentation_wire_codec.cpp`, `${SHARED}/vst3/a.h`, 'dsp/a.h',
    'plugins/seraphis/resources/editor.uidesc', 'plugins/profundum/src/plugin_ids.h', 'plugins/profundum/version.json']) {
    reports(frozenProblems(change(name), commit('feat(x): it (phase 17)', name)), new RegExp(`changes ${name}`));
  }
  reports(frozenProblems(change(`${APP}src/a.ts`), commit('fix: no phase', `${APP}src/a.ts`)), /src\/a\.ts/);
  reports(frozenProblems(change(`${APP}src/a.ts`), commit('fix: phases 17 and 18', `${APP}src/a.ts`)), /src\/a\.ts/);
  reports(frozenProblems(change('dsp/a.h'), commit('fix: phase 18', 'dsp/a.h')), /dsp\/a\.h/);
  clean(frozenProblems(change(`${APP}src/a.ts`), commit('feat: phase 18', `${APP}src/a.ts`)));
  clean(frozenProblems(change(`${HELPER}/a.h`), []));

  reports(listingProblems([], []), /is gone/);
  reports(listingProblems(LISTINGS, change(LISTINGS[0])), /changes .*r1\.txt \(M\)/);
  reports(listingProblems([...LISTINGS, 'plugins/seraphis/tests/data/presentation-schema.r2.txt'], []), /r2\.txt is surplus/);
  clean(listingProblems(LISTINGS, []));

  clean([...frozenProblems(phaseChanges(), phaseCommits()), ...listingProblems(phaseFileNames(), phaseChanges())]);
});

test('8. the phase changes only the paths of rule 1, and its commits name it (tasks.md rule 1, PD9)', () => {
  const change = (name) => [{ status: 'M', file: name }];
  const commit = (subject, name) => [{ id: 'abc', subject, changes: change(name) }];
  reports(scopeProblems([], [], []), /changed no file/);
  for (const name of ['CMakeLists.txt', 'plugins/gradus/src/a.cpp', 'plugins/seraphis/src/ui/panel.cpp', 'tools/lint-finite-bitmask.js', `${FIXTURE}/src/fixture_editor.cpp`,
    'specs/krate-demo-phase13/evidence/lanes.md', '.claude/settings.json', 'plugins/shared/src/ui/a.h', `${TEST_HELPERS}/other.h`]) {
    reports(scopeProblems(change(name), commit('feat: phase 17', name), []), /outside rule 1/);
  }
  reports(scopeProblems(change('tools/a.js'), commit('fix: no phase', 'tools/a.js'), []), /outside rule 1/);
  reports(scopeProblems(change(`${HELPER}/a.h`), commit('fix: no phase', `${HELPER}/a.h`), []), /does not name phase 17/);
  clean(scopeProblems(change('tools/a.js'), commit('docs: phase 25 plan', 'tools/a.js'), []));
  clean(scopeProblems(change('macos.txt'), commit('feat: phase 17', 'macos.txt'), ['macos.txt']));
  clean(scopeProblems(change(`${HELPER}/a.h`), commit('feat: the helper (phase 17)', `${HELPER}/a.h`), []));

  const atStart = listedAtStart(readFile(`${RECORDS_DIR}/start.md`));
  clean(scopeProblems(phaseChanges(), phaseCommits(), atStart));
});

test('SC-009: no machinery in a plugin, no function body among the declarations (line-count.mjs)', async () => {
  for (const [kind, text] of [
    ['mutex', 'std::mutex lock_;'], ['timer', 'SharedPointer<CVSTGUITimer> timer_;'], ['queue', 'std::deque<int> waiting_;'],
    ['provider', 'class P : public IPresentationProvider {};'], ['view class', 'class V : public VSTGUI::CView {};'],
  ]) {
    assert.ok(machineryIn(`${text}\n`).some((hit) => hit.kind === kind), `not reported: ${kind}`);
  }
  assert.equal(functionBodies('bool isKnob(const CView& view) { return true; }\n').length, 1);

  const { exitCode, output, problems, machinery } = await lineCount();
  assert.deepEqual({ problems, machinery }, { problems: [], machinery: [] });
  assert.equal(exitCode, 0, output);
});

test('9. documents: the CLAUDE.md files, the statements, compliance.md (SC-022, FR-047, FR-048; red until T142)', async (t) => {
  const document = `## Presentation API\n${HELPER}, presentation_conformance_probe.h, tools/lint-plugin-presentation.js,\n${EVIDENCE}/test-profile.mjs\n## Next\n`;
  for (const part of [HELPER, 'presentation_conformance_probe.h', 'lint-plugin-presentation.js', 'test-profile.mjs']) {
    reports(pluginDocumentProblems(document.replace(part, '')), /the presentation section lacks/);
  }
  reports(pluginDocumentProblems(document.replace('## Presentation API', '## Other')), /lacks/);
  clean(pluginDocumentProblems(document));
  reports(rootDocumentProblems(document), /presentation-implementers-guide/);
  clean(rootDocumentProblems(`${document}presentation-implementers-guide.md\n`));

  const none = { table: '| a | 1 |\n| b | 2 |', plugins: { profundum: { restFiles: { 'x/big.cpp': 900 } }, seraphis: { restFiles: {} } }, helper: { files: {} }, needsReason: [] };
  const all = `${DEMANDED_STATEMENTS.map(([, text]) => `- ${text}`).join('\n')}\n\n${none.table}\n`;
  for (const [name, text] of DEMANDED_STATEMENTS) reports(statementProblems(all.replace(text, ''), none), new RegExp(`no statement on ${name}$`));
  reports(statementProblems('', none), /no statement on D9/);
  reports(statementProblems(all.replace('| b | 2 |', '| b | 3 |'), none), /lacks the row \| b \| 2 \|/);
  reports(statementProblems(all, { ...none, needsReason: ['profundum'] }), /no reason for the lines of x\/big\.cpp/);
  clean(statementProblems(all, none));
  clean(statementProblems(`${all}\n- \`big.cpp\`: its eighteen menus need their own code.\n`, { ...none, needsReason: ['profundum'] }));
  reports(complianceProblems('x', ''), /no statement/);
  reports(complianceProblems('D9 is\nrefused.', '- D9 is confirmed.\n'), /does not hold "D9 is confirmed\."/);
  clean(complianceProblems('# x\n1. D9 is\n   confirmed.\n', '# y\n- D9 is confirmed.\n'));

  for (const plugin of PRODUCTS) {
    await t.test(`plugins/${plugin}/CLAUDE.md`, () => clean(pluginDocumentProblems(readFile(`plugins/${plugin}/CLAUDE.md`))));
  }
  await t.test('the root CLAUDE.md', () => clean(rootDocumentProblems(readFile('CLAUDE.md'))));
  await t.test('compliance-statements.md', async () => clean(statementProblems(readOrEmpty(STATEMENTS), await lineCount())));
  await t.test('compliance.md, as soon as it exists', () => {
    if (exists(COMPLIANCE)) clean(complianceProblems(readFile(COMPLIANCE), readOrEmpty(STATEMENTS)));
  });
});

test('10. records: no case is lost, every lane has its entry (SC-006; red until T132 and T143)', async (t) => {
  const list = (...names) => `## a_tests\nMatching test cases:\n${names.map((name) => `  ${name}\n      [presentation]\n`).join('')}${names.length} matching test cases\n`;
  reports(caseProblems('', list('A_One'), ''), /cases-before\.txt names no case/);
  reports(caseProblems(list('A_One'), '', ''), /cases-after\.txt names no case/);
  reports(caseProblems(list('A_One', 'A_Two'), list('A_One'), 'A_TwoMore'), /A_Two is gone/);
  clean(caseProblems(list('A_One', 'A_Two'), list('A_One', 'A_New'), '| `A_Two` | the check tabs.selected |'));

  const entries = `${Object.entries(LANES).map(([lane, demands]) => `## Lane ${lane}: x\n${demands.map((d) => (typeof d === 'string' ? d : d.source.replaceAll('\\b', ''))).join(' ')}\n`).join('')}## Order\n`;
  for (const lane of Object.keys(LANES)) reports(laneProblems(entries.replace(`## Lane ${lane}:`, '## Other')), new RegExp(`^${lane}: no entry`));
  reports(laneProblems(entries.replace('lane-w17.mjs', '')), /^W17: its entry lacks lane-w17\.mjs/);
  clean(laneProblems(entries));

  await t.test('the list of cases', () => clean(caseProblems(
    readFile(`${RECORDS_DIR}/cases-before.txt`), readOrEmpty(`${RECORDS_DIR}/cases-after.txt`), readOrEmpty(`${EVIDENCE}/test-edits.md`))));
  await t.test('lanes.md', () => clean(laneProblems(readOrEmpty(`${EVIDENCE}/lanes.md`))));
});
