// The source, document and scope checks of Krate Demo Phase 13 (specs/krate-demo-phase13 tasks.md T080): SC-040, the
// scope half of SC-034, the test half of SC-032 and the rules of plan §7.3.
// Run: node --test specs/krate-demo-phase13/evidence/phase13-sources.test.mjs
//
// One test per rule. A rule is a function over text, file lists or a history that returns the problems it finds. Each
// test calls it first on seeded negatives, which must be reported, and then on the tree, which must have none. A rule
// that has nothing to look at reports that as a problem. "The phase" is the range from the phase base (records/start.md)
// to the commit that adds the closing verdict to compliance.md; while that commit does not exist, to HEAD plus the
// working tree, minus the untracked files that start.md lists (plan PD13).
// The rules over C++ text follow specs/krate-demo-phase11/evidence/phase11-sources.test.mjs, which cannot be imported:
// its tests would run. Reads files and runs git; writes nothing.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { phaseBase, RECORDS_DIR, REPO_ROOT } from './lane-common.mjs';

const PLUGIN = 'plugins/seraphis';
const PRESENTATION_TESTS = `${PLUGIN}/tests/unit/presentation`;
const LISTING_DIR = `${PLUGIN}/tests/data`;
const ROSTER_FILE = `${PLUGIN}/tests/unit/controller/custom_view_test.cpp`;
const TESTS_CMAKE = `${PLUGIN}/tests/CMakeLists.txt`;
const FIXTURE = 'apps/krate-demo/fixture-plugin';
const PHASE_DIR = 'specs/krate-demo-phase13';
const SPEC = `${PHASE_DIR}/spec.md`;
const PLAN = `${PHASE_DIR}/plan.md`;
const COMPLIANCE = `${PHASE_DIR}/compliance.md`;
const STATEMENTS = `${PHASE_DIR}/evidence/compliance-statements.md`;
const REVIEW = `${PHASE_DIR}/evidence/identifier-review.md`;
const CONTRACT = 'specs/krate-demo/contracts/presentation-api.md';
const ROADMAP = 'specs/Krate-demo-roadmap.md';
const LOCK = 'apps/krate-demo/contracts/presentation/v1.lock.json';

const OPTION = 'KRATE_PRESENTATION_API';
const WINDOW_FILE = 'presentation_test_window.cpp';
const SESSION_FILES = ['presentation_session.cpp', 'presentation_session.h'];
const CHECKS_HEADER = 'presentation_conformance_checks.h';
const CONFORMANCE_CHECKS = [
  'checkDiscovery', 'checkErrors', 'checkBounds', 'checkStateEqualsViews', 'checkEventRules', 'checkLifecycle', 'checkPanel',
];
const REVIEW_LINES = 8;
const PAGE_IDS = ['page.cloud', 'page.morph', 'page.body', 'page.atmos', 'page.aether', 'page.fx', 'page.life_env'];

// SC-034's list and, for FR-003, tests/test_helpers. An entry that ends with "/" or "." is a prefix.
const FROZEN = [
  ...['resources/', 'src/processor/', 'src/parameters/', 'src/preset/', 'src/engine/', 'src/update/', 'src/plugin_ids.h',
    'src/ui/drawer_container.', 'tests/block_rate_baseline.txt', 'MANUAL.md', 'CHANGELOG.md', 'version.json']
    .map((entry) => `${PLUGIN}/${entry}`),
  'plugins/profundum/', 'plugins/shared/src/', 'dsp/', 'tests/test_helpers/',
];
const APP = 'apps/krate-demo/';
const APP_ALLOWED = [`${APP}src/engine/`, `${APP}tests/`];
const NEEDS_SUBJECT = [`${PLUGIN}/`, `${PHASE_DIR}/`, `${APP}src/engine/`];
const isUnder = (file, entries) => entries.some((entry) => (/[/.]$/.test(entry) ? file.startsWith(entry) : file === entry));

// ---- Reading ----------------------------------------------------------------------------------------------------

const lf = (text) => text.replaceAll('\r\n', '\n');
const read = (rel) => lf(fs.readFileSync(path.join(REPO_ROOT, rel), 'utf8'));

// Every file under `dir` whose name matches, as { file: repo-relative path, text }.
function filesUnder(dir, pattern) {
  return fs.readdirSync(path.join(REPO_ROOT, dir), { recursive: true, withFileTypes: true })
    .filter((entry) => entry.isFile() && pattern.test(entry.name))
    .map((entry) => path.relative(REPO_ROOT, path.join(entry.parentPath, entry.name)).replaceAll('\\', '/'))
    .sort()
    .map((file) => ({ file, text: read(file) }));
}

const git = (...args) => execFileSync('git', args, {
  cwd: REPO_ROOT, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 64 * 1024 * 1024,
});
const lines = (text) => text.split('\n').filter((line) => line !== '');
const changesOf = (nameStatus) => lines(nameStatus).map((line) => {
  const [status, file] = line.split('\t');
  return { status, file };
});
const textAt = (commit, file) => lf(git('show', `${commit}:${file}`));
const once = (compute) => {
  let result;
  return () => (result ??= { value: compute() }).value;
};

const isClosingReport = (text) => /overall status\W*COMPLETE/i.test(text);

// The commit that adds the closing verdict to compliance.md, or null.
const closingCommit = once(() => lines(git('log', '--reverse', '--diff-filter=AM', '--format=%H', '--', COMPLIANCE))
  .find((commit) => isClosingReport(textAt(commit, COMPLIANCE))) ?? null);

const untrackedAtStart = (record) => [...record.matchAll(/^\?\? (.+)$/gm)].map((m) => m[1]);
function untrackedFiles() {
  const known = untrackedAtStart(read(`${RECORDS_DIR}/start.md`));
  return lines(git('ls-files', '--others', '--exclude-standard')).filter((file) => !known.includes(file))
    .map((file) => ({ status: 'A', file }));
}

const NAME_STATUS = ['--no-renames', '--name-status'];

// What the phase changed as a whole: [{ status, file }].
const phaseChanges = once(() => {
  const closing = closingCommit();
  if (closing !== null) return changesOf(git('diff', ...NAME_STATUS, phaseBase(), closing));
  return [...changesOf(git('diff', ...NAME_STATUS, phaseBase())), ...untrackedFiles()];
});

// The commits of a range, oldest first: [{ id, subject, changes }].
function commitsOf(range, ...paths) {
  const log = git('log', '--reverse', '--topo-order', ...NAME_STATUS, '--format=%x00%h%x09%s', range, '--', ...paths);
  return log.split('\0').slice(1).map((entry) => {
    const [head, ...changes] = lines(entry);
    const [id, subject] = head.split('\t');
    return { id, subject, changes: changesOf(changes.join('\n')) };
  });
}

// The phase's commits; what is not committed yet counts as one more commit of this phase.
function phaseCommits() {
  const closing = closingCommit();
  if (closing !== null) return commitsOf(`${phaseBase()}..${closing}`);
  const pending = [...changesOf(git('diff', ...NAME_STATUS, 'HEAD')), ...untrackedFiles()];
  return [...commitsOf(`${phaseBase()}..HEAD`), { id: 'the working tree', subject: 'phase 13', changes: pending }];
}

// A file as the phase left it: what a later phase changes in it is not compared with the phase base.
const phaseText = (file) => (closingCommit() === null ? read(file) : textAt(closingCommit(), file));

// ---- C++ text ---------------------------------------------------------------------------------------------------

// Blanks comments, and with `strings` also the content of string and character literals. Offsets and lines stay.
const TOKENS = new RegExp([
  /(?<raw>R"(?<tag>[^()\\\s]{0,16})\([\s\S]*?\)\k<tag>")/, /(?<string>"(?:\\.|[^"\\\n])*")/,
  /(?<char>(?<![0-9A-Fa-f])'(?:\\.|[^'\\\n])+')/, /(?<comment>\/\/[^\n]*|\/\*[\s\S]*?\*\/)/,
].map((r) => r.source).join('|'), 'g');
function mask(text, { strings = false } = {}) {
  return text.replace(TOKENS, (token, ...rest) => {
    const isComment = rest.at(-1).comment !== undefined;
    return isComment || strings ? token.replace(/[^\n]/g, ' ') : token;
  });
}

const includesOf = (text) => [...mask(text).matchAll(/^[ \t]*#[ \t]*include[ \t]*[<"]([^>"\n]+)[>"]/gm)].map((m) => m[1]);
const baseName = (file) => file.split('/').at(-1);
const caseNamesOf = (text) => [...mask(text).matchAll(/\bTEST_CASE\s*\(\s*"([^"]+)"/g)].map((m) => m[1]);

// The offset after the bracket that closes the one at `open`; the end of the text when it never closes.
function afterClosing(code, open, close) {
  const opening = code[open];
  let depth = 0;
  for (let i = open; i < code.length; ++i) {
    if (code[i] === opening) ++depth;
    else if (code[i] === close && --depth === 0) return i + 1;
  }
  return code.length;
}

// [start, end) of the body of the TEST_CASE whose macro begins at `at`; null without a body. `code` has no strings.
function bodyOfCase(code, at) {
  const body = code.indexOf('{', afterClosing(code, code.indexOf('(', at), ')'));
  return body < 0 ? null : [body, afterClosing(code, body, '}')];
}

function testCaseBodies(text) {
  const code = mask(text, { strings: true });
  return [...code.matchAll(/\bTEST_CASE\s*\(/g)].map((m) => bodyOfCase(code, m.index))
    .filter((body) => body !== null).map(([start, end]) => code.slice(start, end));
}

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

// ---- Rules over sources -------------------------------------------------------------------------------------------

// Runs `rule(file, text)` over the files. Nothing to look at is itself a problem.
function overFiles(files, rule) {
  if (files.length === 0) return ['no file to check'];
  return files.flatMap(({ file, text }) => rule(file, text).map((problem) => `${file}: ${problem}`));
}

// `files`: every source of the phase base, { file, before, now }; `now` is null when the file is gone.
function offTextProblems(files) {
  if (files.length === 0) return ['no file to check'];
  return files.flatMap(({ file, before, now }) => {
    if (now === null) return [`${file}: is gone`];
    return compact(offText(now)) === compact(mask(before)) ? [] : [`${file}: its OFF text differs from the phase base`];
  });
}

const WIN32_HEADER = new RegExp('^(?:windows|windowsx|windef|winbase|winuser|wingdi|winnt|commctrl|commdlg|shellapi|'
  + 'shlobj|shlwapi|objbase|ole2|olectl|dwmapi|uxtheme)\\.h$', 'i');
const isWin32Include = (include) => WIN32_HEADER.test(baseName(include)) || /(?:^|\/)platform\/win32\//i.test(include);
const WIN32_TYPE = new RegExp('\\b(?:HWND|HINSTANCE|HMODULE|HDC|HMENU|HFONT|HBITMAP|HCURSOR|HICON|HBRUSH|HRGN|HKEY|'
  + 'HMONITOR|HANDLE|HRESULT|LRESULT|WPARAM|LPARAM|DWORD|UINT|LPC?W?STR|WNDCLASS(?:EX)?[AW]?|WNDPROC|WINAPI|CALLBACK|'
  + 'RECT|POINT|MSG|PAINTSTRUCT|_?WIN(?:32|64))\\b', 'g');

// The platform frame's showTooltip takes the rectangle and the text (vstgui/lib/platform/iplatformframe.h:45); the
// presentation editor's own function of that name takes a row.
function callsPlatformTooltip(code) {
  return [...code.matchAll(/([\w)\]]+)\s*(?:->|\.)\s*showTooltip\s*\(/g)].some((m) => {
    const open = m.index + m[0].length - 1;
    const before = code.slice(Math.max(0, m.index - 40), m.index + m[1].length);
    return /platform_?frame\w*(?:\s*\(\s*\))?$/i.test(before) || code.slice(open, afterClosing(code, open, ')')).includes(',');
  });
}

const platformProblems = (files) => overFiles(files, (_file, text) => {
  const code = mask(text, { strings: true });
  const problems = includesOf(text).filter(isWin32Include).map((include) => `includes the Win32 header ${include}`);
  problems.push(...new Set([...code.matchAll(WIN32_TYPE)].map((m) => `names ${m[0]}`)));
  if (callsPlatformTooltip(code)) problems.push('calls IPlatformFrame::showTooltip');
  if (/\bsetupGenericOptionMenu\s*\(\s*(?:false|0)\b/.test(code)) problems.push('calls setupGenericOptionMenu(false)');
  return problems;
});

const processorProblems = (files) => overFiles(files, (_file, text) => includesOf(text)
  .filter((include) => /presentation/i.test(include)).map((include) => `includes ${include}`));

function testWindowProblems(files) {
  const problems = overFiles(files, (file, text) => {
    const code = mask(text);
    const found = [];
    if (baseName(file) !== WINDOW_FILE) {
      found.push(...includesOf(text).filter(isWin32Include).map((include) => `includes the Win32 header ${include}`));
    }
    const shows = /\bShowWindow\w*|\bWS_VISIBLE\b|\bSWP_SHOWWINDOW\b/.exec(code);
    if (shows) found.push(`shows a window: ${shows[0]}`);
    const input = /\b(?:SendInput|mouse_event|keybd_event|SetCursorPos|(?:Post|PostThread|Send|SendNotify)Message\w*)\b/.exec(code);
    if (input) found.push(`sends input or a window message: ${input[0]}`);
    return found;
  });
  const helper = files.filter(({ file }) => baseName(file) === WINDOW_FILE);
  if (helper.length !== 1 || !includesOf(helper[0].text).includes('windows.h')) {
    problems.push(`${WINDOW_FILE} is not the one file that includes windows.h`);
  }
  return problems;
}

// Every way the Seraphis tests have to make a controller or an editor: new, make_unique and the like, a variable, the
// class factory, createView, and the shared helpers and fixtures that make one of their own.
const MAKES_CONTROLLER_OR_EDITOR = [
  /\bnew\s+(?:::)?(?:\w+::)*(?:Controller|KrateVST3Editor|VST3Editor)\b/,
  /\bmake_(?:unique|shared|owned)\s*<\s*(?:::)?(?:\w+::)*(?:Controller|KrateVST3Editor|VST3Editor)\s*>/,
  /\b(?:Controller|KrateVST3Editor|VST3Editor)\s+\w+\s*[;({=]/,
  /\bController::createInstance\b/, /\bcreateView\s*\(/,
  /\b(?:ConnectedPair|ZoomProbeEditor|openEditorAndCountSharedViews|exerciseEditorZoom|checkPresetStatePaths)\b/,
];
function sessionProblems(files) {
  const makes = (text) => MAKES_CONTROLLER_OR_EDITOR.map((r) => r.exec(mask(text, { strings: true }))).find(Boolean);
  const problems = overFiles(files, (file, text) => {
    const hit = SESSION_FILES.includes(baseName(file)) ? undefined : makes(text);
    return hit ? [`creates a controller or an editor: ${hit[0]}`] : [];
  });
  // The patterns still see how the session class does it; otherwise this rule proves nothing.
  if (!files.some(({ file, text }) => SESSION_FILES.includes(baseName(file)) && makes(text))) {
    problems.push('no creation found in the session class');
  }
  return problems;
}

const isHeaderOf = (include, headers) => {
  const tail = include.replace(/^(?:\.\.?\/)+/, '');
  return headers.some((header) => `/${header}`.endsWith(`/${tail}`));
};

// `foreign`: the headers of Profundum and of the fixture plugin; `own`: those a Seraphis file may mean. Both plugins have
// files of the same name, so an include is foreign when its path says so or when only a foreign header has that name.
function foreignIncludeProblems(files, foreign, own) {
  if (foreign.length === 0 || own.length === 0) return ['no header to look for'];
  return overFiles(files, (_file, text) => includesOf(text)
    .filter((include) => /(?:^|\/)(?:profundum|fixture)[-_/]/i.test(include)
      || (isHeaderOf(include, foreign) && !isHeaderOf(include, own)))
    .map((include) => `includes ${include}`));
}

// DS11: the roster test reads the headers of src/ui/ only, so no view class may stand in a .cpp file or in a
// presentation header of the controller.
const outsideTheRoster = ({ file }) => file.endsWith('.cpp') || /\/src\/controller\/presentation_\w+\.h$/.test(file);
const CLASS_WITH_BASES = /\b(?:class|struct)\s+((?:[^:;{}()]|::|\([^()]*\))*?)\s*:(?!:)([^{;]*)\{/g;
const VIEW_BASE = /(?:^|[\s,])(?:::)?(?:VSTGUI::)?C[A-Z]\w*|\bArcKnob\b/;
const viewClassProblems = (files) => overFiles(files.filter(outsideTheRoster), (_file, text) =>
  [...mask(text, { strings: true }).matchAll(CLASS_WITH_BASES)].filter(([, , bases]) => VIEW_BASE.test(bases))
    .map(([, name, bases]) => `${name} has the view base ${bases.trim()}`));

// A test hook of the product code: one declaration, one definition, no other mention under src, called by a test.
function testHookProblems(sources, tests, className, name) {
  if (sources.length === 0 || tests.length === 0) return ['no file to check'];
  const mentions = sources.flatMap(({ file, text }) => {
    const code = mask(text, { strings: true });
    return [...code.matchAll(new RegExp(`\\b${name}\\b`, 'g'))].map((m) => {
      const before = code.slice(0, m.index);
      const isDefinition = file.endsWith('.cpp') && new RegExp(`\\bvoid\\s+${className}::$`).test(before);
      const isDeclaration = file.endsWith('.h') && /\bvoid\s+$/.test(before);
      return { file, kind: isDefinition ? 'definition' : isDeclaration ? 'declaration' : 'use' };
    });
  });
  const problems = mentions.filter(({ kind }) => kind === 'use').map(({ file }) => `${file}: uses ${name}`);
  for (const kind of ['declaration', 'definition']) {
    const count = mentions.filter((mention) => mention.kind === kind).length;
    if (count !== 1) problems.push(`${name}: ${count} ${kind}s`);
  }
  const call = new RegExp(`(?:->|\\.)\\s*${name}\\s*\\(`);
  if (!tests.some(({ text }) => call.test(mask(text, { strings: true })))) problems.push(`${name}: no test calls it`);
  return problems;
}

// A test seam that is a flag: declared false once, only ever read as a condition under src, set by a test.
function testFlagProblems(sources, tests, name) {
  if (sources.length === 0 || tests.length === 0) return ['no file to check'];
  let declarations = 0;
  const problems = sources.flatMap(({ file, text }) => {
    const rest = mask(text, { strings: true }).replace(new RegExp(`\\bbool\\s+${name}\\s*=\\s*false\\s*;`, 'g'), () => {
      ++declarations;
      return '';
    }).replace(new RegExp(`\\bif\\s*\\(\\s*!?\\s*\\w+\\s*(?:->|\\.)\\s*${name}\\s*\\)`, 'g'), '');
    return new RegExp(`\\b${name}\\b`).test(rest) ? [`${file}: does more with ${name} than read it`] : [];
  });
  if (declarations !== 1) problems.push(`${name}: ${declarations} declarations with the value false`);
  const set = new RegExp(`(?:->|\\.)\\s*${name}\\s*=\\s*true\\b`);
  if (!tests.some(({ text }) => set.test(mask(text, { strings: true })))) problems.push(`${name}: no test sets it`);
  return problems;
}

// ---- Rules over the existing tests (SC-032, FR-057) ------------------------------------------------------------------

const ROSTER_CASE = 'Seraphis_Phase11_ViewSurface_IsExactlyThreePlusSubController';
const ROSTER_HEADING = '// T024 - the view-surface bound';

// The text before and after the roster case with its own helpers, which start at the heading; null when not found.
function aroundRoster(text) {
  const start = text.indexOf(ROSTER_HEADING);
  const at = text.indexOf(`TEST_CASE("${ROSTER_CASE}"`);
  const body = start < 0 || at < start ? null : bodyOfCase(mask(text, { strings: true }), at);
  if (body === null) return null;
  return { before: text.slice(0, start), after: text.slice(body[1]), cases: caseNamesOf(text.slice(start, body[1])) };
}

function existingTestProblems(changes, rosterBefore, rosterNow) {
  if (changes.length === 0) return ['the phase changed no file'];
  const problems = changes
    .filter(({ status, file }) => status !== 'A' && file.startsWith(`${PLUGIN}/tests/`) && ![ROSTER_FILE, TESTS_CMAKE].includes(file))
    .map(({ status, file }) => `the phase changes ${file} (${status})`);
  const [before, now] = [rosterBefore, rosterNow].map(aroundRoster);
  if (before === null || now === null) return [...problems, `${ROSTER_CASE} is not found`];
  if (before.before !== now.before || before.after !== now.after) {
    problems.push(`${ROSTER_FILE} changes outside ${ROSTER_CASE} and its helpers`);
  }
  if (now.cases.length !== 1) problems.push(`${now.cases.length} cases between the roster's heading and its end`);
  return problems;
}

// ---- Rules over the conformance checks ------------------------------------------------------------------------------

const conformanceIncludeProblems = (files, seraphisHeaders) => overFiles(files, (_file, text) => includesOf(text)
  .filter((include) => include !== CHECKS_HEADER && isHeaderOf(include, seraphisHeaders))
  .map((include) => `includes Seraphis' ${include}`));

function conformanceCallProblems(header, cmake, files) {
  const declared = [...mask(header).matchAll(/\bvoid\s+(check\w+)\s*\(/g)].map((m) => m[1]);
  const listed = cmake.replace(/#.*/g, '').match(/[\w./]+_test\.cpp/g) ?? [];
  const bodies = files.filter(({ file }) => listed.some((entry) => `/${file}`.endsWith(`/${entry}`)))
    .flatMap(({ text }) => testCaseBodies(text));
  if (bodies.length === 0) return ['no test case to check'];
  return [
    ...CONFORMANCE_CHECKS.filter((name) => !declared.includes(name)).map((name) => `${name} is not declared`),
    ...declared.filter((name) => !bodies.some((body) => new RegExp(`\\b${name}\\s*\\(`).test(body)))
      .map((name) => `${name} is called in no test case`),
  ];
}

// ---- Rules over Appendix A, the listing and the review -----------------------------------------------------------------

// The text from the line that matches `from` to the next one after it that matches `to`.
function section(text, from, to) {
  const start = text.search(from);
  if (start < 0) return '';
  const body = text.indexOf('\n', start) + 1;
  const end = text.slice(body).search(to);
  return text.slice(start, end < 0 ? undefined : body + end);
}

// The listing's blocks: element identifier -> { type, label, parent, related, ... }.
function listingElements(listing) {
  const elements = new Map();
  for (const block of listing.split(/^(?=\[)/m).filter((text) => text.startsWith('['))) {
    const [head, ...fields] = lines(block);
    elements.set(head.slice(1, -1), Object.fromEntries(fields.map((field) => {
      const space = field.indexOf(' ');
      return [field.slice(0, space), field.slice(space + 1)];
    })));
  }
  return elements;
}

// Appendix A: { parameters: [semantic ID], views: Map element -> { type, label, parent, related }, problems }.
function appendixA(spec) {
  const text = section(spec, /^## Appendix A/m, /^## /m);
  const parameters = [];
  const views = new Map();
  for (const [, title, parameter, elements, type] of
    text.matchAll(/^\| *\d+ *\| *([^|]*?) *\| *`([^`|]+)` *\| *([^|]*?) *\| *(\w+) *\|$/gm)) {
    parameters.push(parameter);
    for (const [, element] of elements.matchAll(/`([^`]+)`/g)) {
      const area = element.split('.')[0];
      views.set(element, { type, label: title, parent: ['header', 'macros'].includes(area) ? '-' : `page.${area}`, related: parameter });
    }
  }
  const [, parameterCount, viewCount] = /^All (\d+) parameters and (\d+) parameter-bound views/m.exec(text) ?? [];
  const problems = [];
  if (new Set(parameters).size !== Number(parameterCount)) {
    problems.push(`Appendix A names ${new Set(parameters).size} different parameters, not ${parameterCount}`);
  }
  if (views.size !== Number(viewCount)) problems.push(`Appendix A names ${views.size} different views, not ${viewCount}`);
  return { parameters, views, problems };
}

function appendixProblems(spec, listing) {
  const { views, problems } = appendixA(spec);
  const elements = listingElements(listing);
  if (elements.size === 0) return ['the listing has no element'];
  return [
    ...problems,
    ...[...views].flatMap(([id, view]) => {
      const element = elements.get(id);
      if (element === undefined) return [`${id} is not in the listing`];
      return Object.keys(view).filter((key) => element[key] !== view[key])
        .map((key) => `${id}: ${key} is "${element[key]}" in the listing and "${view[key]}" in Appendix A`);
    }),
    ...[...elements].filter(([id, { related }]) => related !== '-' && !views.has(id))
      .map(([id]) => `${id} has a parameter and is not in Appendix A`),
  ];
}

// The identifiers of one review table are exactly `expected`, each once and each passed.
function reviewTableProblems(review, heading, expected) {
  const rows = [...section(review, heading, /^## /m).matchAll(/^\| *\d+ *\| *`([^`|]+)` *\|.*\| *([^|]*?) *\|$/gm)];
  const reviewed = rows.map((m) => m[1]);
  return [
    ...expected.filter((id) => !reviewed.includes(id)).map((id) => `${id} is not reviewed`),
    ...reviewed.filter((id) => !expected.includes(id)).map((id) => `${id} is reviewed and does not exist`),
    ...reviewed.filter((id, i) => reviewed.indexOf(id) !== i).map((id) => `${id} is reviewed twice`),
    ...rows.filter((m) => m[2] !== 'passed').map((m) => `${m[1]}: ${m[2] || 'no verdict'}`),
  ];
}

function reviewProblems(review, elements, parameters) {
  if (elements.length === 0 || parameters.length === 0) return ['no identifier to look for'];
  const verdicts = [...section(review, /^## Verdicts$/m, /^## /m).matchAll(/^\| *(\d+) *\|[^|]*\| *([^|]*?) *\| *([^|]*?) *\|/gm)];
  const problems = [
    ...reviewTableProblems(review, /^## The \d+ element identifiers$/m, elements),
    ...reviewTableProblems(review, /^## The \d+ parameter IDs$/m, parameters),
  ];
  for (let line = 1; line <= REVIEW_LINES; ++line) {
    const found = verdicts.filter((m) => Number(m[1]) === line);
    if (found.length !== 1 || found[0][2] !== 'passed') {
      problems.push(`checklist line ${line}: ${found.map((m) => m[2]).join(', ') || 'no verdict'}`);
    } else if (found[0][3] === '') {
      problems.push(`checklist line ${line}: no reason`);
    }
  }
  return problems;
}

// ---- Rules over the scope (SC-034, PD13) ------------------------------------------------------------------------------

function unchangedProblems(changes, files) {
  if (changes.length === 0) return ['the phase changed no file'];
  return changes.filter(({ file }) => files.includes(file)).map(({ file }) => `the phase changes ${file}`);
}

const phasesNamed = (subject) => [...subject.matchAll(/\bphases?\s+(\d+(?:(?:\s*,\s*|\s+and\s+|\s+to\s+)\d+)*)/gi)]
  .flatMap((m) => m[1].match(/\d+/g).map(Number));

// `diff`: the whole change of the phase. `commits`: the same range commit by commit.
function scopeProblems(diff, commits) {
  if (diff.length === 0) return ['the phase changed no file'];
  const named = ({ id, subject }) => `${id} "${subject}"`;
  return [
    ...diff.filter(({ file }) => isUnder(file, FROZEN)).map(({ file }) => `rule 1: the phase changes ${file}`),
    ...commits.flatMap((commit) => {
      const phases = phasesNamed(commit.subject);
      if (phases.length > 0 && !phases.includes(13)) return [];
      return commit.changes.filter(({ file }) => file.startsWith(APP) && !isUnder(file, APP_ALLOWED))
        .map(({ file }) => `rule 2: ${named(commit)} changes ${file}`);
    }),
    ...commits.filter(({ subject }) => !/\bphase 13\b/i.test(subject)).flatMap((commit) => commit.changes
      .filter(({ file }) => isUnder(file, NEEDS_SUBJECT))
      .map(({ file }) => `rule 3: ${named(commit)} changes ${file} and does not name phase 13`)),
  ];
}

// ---- Rules over the listing's history (FR-018) ---------------------------------------------------------------------------

const revisionOf = (file) => Number(/^presentation-schema\.r(\d+)\.txt$/.exec(baseName(file))?.[1] ?? NaN);
const isListing = (file) => baseName(file).startsWith('presentation-schema.');

// Exactly r1 to rN, N being the declared schemaRevision.
function fileSetProblems(names, declared) {
  if (!Number.isInteger(declared) || declared < 1) return ['no declared schemaRevision'];
  const expected = Array.from({ length: declared }, (_, i) => `presentation-schema.r${i + 1}.txt`);
  const present = names.filter(isListing).map(baseName);
  return [
    ...expected.filter((name) => !present.includes(name)).map((name) => `${name} is missing`),
    ...present.filter((name) => !expected.includes(name)).map((name) => `${name} is surplus`),
  ];
}

// `commits`: those after the closing commit, oldest first. `revision`: the highest one at the closing commit.
function historyProblems(commits, revision) {
  if (!Number.isInteger(revision) || revision < 1) return ['no listing at the closing commit'];
  const problems = [];
  let last = revision;
  for (const { id, changes } of commits) {
    const listings = changes.filter(({ file }) => isListing(file));
    if (listings.length === 0) continue;
    problems.push(...listings.filter(({ status }) => status !== 'A').map(({ status, file }) => `${id}: ${status} ${file}`));
    const added = listings.filter(({ status }) => status === 'A').map(({ file }) => revisionOf(file));
    if (added.length !== 1 || added[0] !== last + 1) problems.push(`${id}: does not add exactly revision ${last + 1}`);
    last = Math.max(last, ...added.filter(Number.isInteger));
  }
  return problems;
}

// ---- Rules over the documents of T081 ---------------------------------------------------------------------------------

const flat = (text) => text.replace(/\s+/g, ' ').trim();

// The list item at the margin that starts with `from`, nested lines included: up to the next item, a heading or a
// blank line. Empty when there is none.
function listItem(text, from) {
  const start = `\n${text}`.indexOf(`\n${from}`);
  if (start < 0) return '';
  const end = text.slice(start + 1).search(/^(?:- |#|\n)/m);
  return text.slice(start, end < 0 ? undefined : start + 1 + end).trimEnd();
}

// Plan §4's table for FR-054: contract row -> [{ name, sc }].
function plannedProofs(plan) {
  const rows = new Map();
  const table = section(plan, /^\*\*`presentation-api\.md`\*\* \(FR-054\)/m, /^---$/m);
  for (const [, cell, names, criteria] of table.matchAll(/^\| *(FR-[^|]*?) *\| *([^|]*?) *\| *([^|]*?) *\|$/gm)) {
    const numbers = cell.replace(/FR-(\d{3}) to FR-(\d{3})/g, (_, from, to) =>
      Array.from({ length: to - from + 1 }, (_unused, i) => `FR-${String(Number(from) + i).padStart(3, '0')}`).join(', '));
    const scs = criteria.match(/SC-\d{3}/g) ?? [];
    const proofs = (names.match(/Seraphis_\w+/g) ?? []).map((name, i) => ({ name, sc: scs[i] }));
    for (const fr of numbers.match(/FR-\d{3}/g)) rows.set(fr, proofs);
  }
  return rows;
}

function provedByProblems(contract, plan, caseNames) {
  const planned = plannedProofs(plan);
  if (planned.size === 0) return ['the plan has no table for FR-054'];
  const rows = new Map([...section(contract, /^## Proved by$/m, /^## /m).matchAll(/^\| (FR-\d{3}) \|.*\|([^|]*)\|$/gm)]
    .map((m) => [m[1], m[2]]));
  return [
    ...[...planned].flatMap(([fr, proofs]) => {
      const provedBy = rows.get(fr);
      if (provedBy === undefined) return [`${fr}: no row`];
      return proofs.flatMap(({ name, sc }) => {
        // From the case's name to the next case's: its SC number stands there.
        const own = new RegExp(`\\b${name}\\b(?:(?!\\b(?:Seraphis|Profundum|KrateDemoFixture)_)[^])*`).exec(provedBy)?.[0];
        if (own === undefined) return [`${fr}: does not name ${name}`];
        return own.includes(sc) ? [] : [`${fr}: ${name} without ${sc}`];
      });
    }),
    ...[...rows].flatMap(([fr, provedBy]) => (provedBy.match(/\bSeraphis_\w+/g) ?? [])
      .filter((name) => !caseNames.includes(name)).map((name) => `${fr}: there is no case ${name}`)),
  ];
}

const PANEL_ITEM = '- Not needed on Profundum';
const PANEL_PROOF = `On Seraphis: \`Seraphis_PresentationPanel\`, SC-008 of \`${SPEC}\`.`;

// FR-054: only the "Proved by" section and the line on expand and collapse change.
function contractProblems(contract, base) {
  const outside = (text) => [section(text, /^## Proved by$/m, /^## /m), listItem(text, PANEL_ITEM)]
    .reduce((rest, part) => rest.replace(part, () => ''), text);
  const [before, now] = [base, contract].map((text) => flat(listItem(text, PANEL_ITEM)));
  const problems = [];
  if (before === '' || !now.startsWith(before)) problems.push('the line on expand and collapse was rewritten');
  if (!now.includes(PANEL_PROOF)) problems.push(`the line on expand and collapse lacks "${PANEL_PROOF}"`);
  if (outside(contract) !== outside(base)) problems.push('the contract changes outside its proofs');
  return problems;
}

const missing = (text, demands) => demands.filter((demand) => (typeof demand === 'string'
  ? !text.includes(demand) : !demand.test(text))).map((demand) => `lacks ${demand}`);

const ROSTER_DEMANDS = [/exactly three/i, /exactly two/i, 'PresentationHighlightView', 'PresentationTooltipView', OPTION];
const PRESENTATION_DEMANDS = [
  OPTION, 'src/controller/presentation_', 'src/ui/presentation_', 'tests/unit/presentation/',  // the option, the files
  /menus?\b/i, /zoom/i, /right-click/i, /(?:in|inside) the frame/i, /reaches the host once/i,  // the ON-only behaviours
  /table row/i, 'schemaRevision', 'presentation-schema.r',                                      // the two rules
  `${PHASE_DIR}/evidence/test-profile.mjs`, 'run-gate.js', 'seraphis_tests',                    // the test command
];
const claudeProblems = (text) => [
  ...missing(flat(section(text, /^### The custom-view roster/m, /^##/m)), ROSTER_DEMANDS).map((p) => `the roster section ${p}`),
  ...missing(flat(section(text, /^## .*Presentation/m, /^## /m)), PRESENTATION_DEMANDS).map((p) => `the presentation section ${p}`),
];

// The lines that `now` adds to `base`; null when a line of `base` was changed, moved or removed.
function addedLines(base, now) {
  const kept = base.split('\n');
  const added = now.split('\n').filter((line) => {
    if (line !== kept[0]) return true;
    kept.shift();
    return false;
  });
  return kept.length === 0 ? added : null;
}

const SELECTION_ITEM = '- 🔶 Page and tab selection runs';
function roadmapProblems(roadmap, base) {
  const phase18 = (text) => section(text, /^### Phase 18:/m, /^### /m);
  const problems = [];
  const added = phase18(base) === '' ? null : addedLines(phase18(base), phase18(roadmap));
  if (added === null) {
    problems.push('Phase 18: the existing text was changed');
  } else {
    problems.push(...missing(flat(added.join('\n')), ['Appendix A', SPEC, /parameter IDs?/i, ...PAGE_IDS])
      .map((p) => `Phase 18: the added line ${p}`));
  }
  const [before, now] = [base, roadmap].map((text) => flat(listItem(text, SELECTION_ITEM)));
  if (before === '' || !now.startsWith(before)) return [...problems, 'page and tab selection: the existing line was changed'];
  return [...problems, ...missing(now.slice(before.length), ['Seraphis', '`select`', /only the page/i, /not open the drawer/i, 'DS7', SPEC])
    .map((p) => `page and tab selection: the note ${p}`)];
}

// What FR-055, FR-060 and risk R5 demand: [name, a text that says it, what one paragraph or list item must hold].
const DEMANDED_STATEMENTS = [
  ['§14.6 item 5', '§14.6 item 5 is closed on Seraphis.', /item 5\b/i, /closed/i, /Seraphis/],
  ['§14.6 item 1', 'Item 1 is closed for every element type that the two plugins have.', /item 1\b/i, /closed/i, /element type/i],
  ['scroll_to', '`scroll_to` stays open until Phase 19 or 20; it is proven on the fixture.', /scroll_to/, /Phase 19/, /\b20\b/, /fixture/i],
  ['§14.6 item 10', 'Item 10 is left to Phase 17.', /item 10\b/i, /Phase 17/],
  ['DS7', 'DS7 departs from roadmap :1370, because `expand` opens the drawer (Clarifications Q5).', /DS7/, /1370/, /because|reason/i, /\bQ5\b/],
  ['Phase 12 FR-046', 'FR-063 amends Phase 12 FR-046.', /Phase 12/, /FR-046/, /FR-063/],
  ['the limit of DS10', 'DS10: clearing the highlight of one of the six covered controls can fail a take.', /DS10/, /\bsix\b/i, /highlight/i, /\btake\b/i],
  ['bug 1, the chevron', 'The DEEP chevron points up after a tab click opened the drawer.', /DEEP/, /chevron/i, /\btab\b/i],
  ['bug 2, two clicks', 'The Presets button needs two clicks after the browser was closed by its own button.',
    /two clicks|second click|twice/i, /Presets button/, /own (?:close )?button/i],
  ['bug 3, dead controls', 'The drawer, Presets and EDIT controls are dead after one of two editors closes.', /\bEDIT\b/, /drawer/i, /\btwo editors\b/i],
  ['the separate task', 'The three bugs are suggested to the user as a separate task.', /suggested to the user/i, /separate task/i],
  ['the headless cases', 'The headless cases do not redirect the settings.', /headless/i, /settings/i, /redirect/i],
  ['the covered controls', 'Phase 18: a validator rule, or a `visibleChanges` rule that knows covered elements.',
    /Phase 18/, /validator rule/i, /visibleChanges/],
  ['the run-time refusal', 'Phase 18: a validator rule for the run-time refusal `element_not_shown`.', /Phase 18/, /validator rule/i, /refus/i],
  ['the note of R5', 'The first editor\'s Presets button can remove a browser whose Import dialog is open, in the published plugin too.',
    /Presets button/, /Import/, /published plugin/i],
];

// Paragraphs, list items at the margin and table rows, without headings, list marks and line breaks.
const blocksOf = (text) => text.split(/\n[ \t]*\n|\n(?=- |\d+\. |#|\|)/).map((block) => flat(block).replace(/^(?:- |\d+\. )/, ''))
  .filter((block) => block !== '' && !block.startsWith('#'));

function statementProblems(statements) {
  const blocks = blocksOf(statements);
  return DEMANDED_STATEMENTS.filter(([, , ...demands]) => !blocks.some((block) => missing(block, demands).length === 0))
    .map(([name]) => `no statement on ${name}`);
}

function complianceProblems(compliance, statements) {
  const blocks = blocksOf(statements);
  if (blocks.length === 0) return ['no statement to look for'];
  return blocks.filter((block) => !flat(compliance).includes(block)).map((block) => `compliance.md does not hold "${block}"`);
}

// ---- The tests: sources ---------------------------------------------------------------------------------------------------

const reports = (problems, pattern) => assert.ok(problems.some((p) => pattern.test(p)), `not reported: ${pattern}\n${problems.join('\n')}`);
const clean = (problems) => assert.deepEqual(problems, []);
const file = (name, text) => [{ file: name, text }];

const CPP = /\.(?:h|cpp)$/;
const presentationTests = () => filesUnder(PRESENTATION_TESTS, CPP);
const pluginSources = () => filesUnder(`${PLUGIN}/src`, CPP);
const pluginTests = () => filesUnder(`${PLUGIN}/tests`, CPP);
const headersOf = (files) => files.map((source) => source.file).filter((name) => name.endsWith('.h'));
const committedListing = () => read(`${LISTING_DIR}/presentation-schema.r1.txt`);

test('OFF text: every source file of the phase base still says the same without the option (SC-040, FR-001)', () => {
  const check = (before, now) => offTextProblems([{ file: 'a.h', before, now }]);
  const guarded = 'int a;\n#if KRATE_PRESENTATION_API\nint b;\n#if X\nint c;\n#else\nint d;\n#endif\n#else\nint e;\n#endif\n';
  reports(offTextProblems([]), /no file/);
  reports(check('int a;\n', null), /is gone/);
  reports(check('int a;\n', 'int a;\nint b;\n'), /differs/);
  reports(check('int a;\n', guarded), /differs/);
  reports(check('int a;\n', 'int a;\n#ifdef KRATE_PRESENTATION_API\nint b;\n#endif\n'), /differs/);
  reports(check('int a;\n', 'int a;\n#if !KRATE_PRESENTATION_API\nint b;\n#endif\n'), /differs/);
  reports(check('int a;\n', 'int a;\n#if KRATE_PRESENTATION_API\n#elif X\nint b;\n#endif\n'), /differs/);
  reports(check('#if X\nint a;\n#endif\n', '#if X\n#if KRATE_PRESENTATION_API\n#endif\n#endif\n'), /differs/);
  reports(check('f("a b");\n', 'f("a  b");\n'), /differs/);
  reports(check('int a;\n', 'inta;\n'), /differs/);
  clean(check('int a; int e;\n', guarded));
  clean(check('#if X\nint a; // old\n#else\nint b;\n#endif\n',
    '#if X\nint  a;\n#else\n/* new */ int b;\n#if KRATE_PRESENTATION_API\nint c;\n#endif\n#endif\n'));

  const base = phaseBase();
  const changes = phaseChanges();
  const files = lines(git('ls-tree', '-r', '--name-only', base, '--', `${PLUGIN}/src/`)).filter((name) => CPP.test(name));
  assert.ok(changes.some((change) => change.file === `${PLUGIN}/src/controller/controller.cpp`), 'controller.cpp is not in the diff');
  clean(offTextProblems(files.map((name) => {
    const isGone = changes.some((change) => change.file === name && change.status === 'D');
    return { file: name, before: textAt(base, name), now: isGone ? null : phaseText(name) };
  })));
});

test('product sources: no Win32 header or type, no platform tooltip, no setupGenericOptionMenu(false) (SC-040, FR-006)', () => {
  reports(platformProblems([]), /no file/);
  reports(platformProblems(file('a.cpp', '#include <Windows.h>\n')), /Win32 header Windows\.h/);
  reports(platformProblems(file('a.cpp', '#include "vstgui/lib/platform/win32/win32frame.h"\n')), /Win32 header/);
  reports(platformProblems(file('a.cpp', 'void f(HWND window);\n')), /names HWND/);
  reports(platformProblems(file('a.cpp', 'frame->getPlatformFrame()->showTooltip(area);\n')), /showTooltip/);
  reports(platformProblems(file('a.cpp', 'p->showTooltip(CRect(0, 0, 1, 1), text);\n')), /showTooltip/);
  reports(platformProblems(file('a.cpp', 'p->setupGenericOptionMenu( false );\n')), /setupGenericOptionMenu/);
  clean(platformProblems(file('a.cpp', '// HWND\neditor_->showTooltip(row);\np->setupGenericOptionMenu(true, &t);\n')));

  const sources = pluginSources();
  assert.ok(sources.some(({ text }) => text.includes(OPTION)), 'no guarded file');
  clean(platformProblems(sources));
});

test('no Profundum and no fixture header is included (SC-040, FR-003)', () => {
  const foreign = ['plugins/profundum/src/controller/only_there.h', 'plugins/profundum/src/plugin_ids.h', 'f/src/fixture_ids.h'];
  const own = ['plugins/seraphis/src/plugin_ids.h'];
  const check = (text) => foreignIncludeProblems(file('a.cpp', text), foreign, own);
  reports(foreignIncludeProblems([], foreign, own), /no file/);
  reports(foreignIncludeProblems(file('a.cpp', 'int x;\n'), [], own), /no header/);
  reports(check('#include "controller/only_there.h"\n'), /only_there\.h/);
  reports(check('#include "../../profundum/src/plugin_ids.h"\n'), /profundum/);
  reports(check('#include "fixture_ids.h"\n'), /fixture_ids\.h/);
  reports(check('#include "../fixture-plugin/src/x.h"\n'), /x\.h/);
  clean(check('#include "plugin_ids.h"\n#include <vector>\n// #include "fixture_ids.h"\n'));

  const seraphis = [...pluginSources(), ...pluginTests()];
  const shared = [...filesUnder('plugins/shared/src', CPP), ...filesUnder('tests/test_helpers', CPP)];
  const [profundum, fixture] = ['plugins/profundum', FIXTURE].map((dir) => headersOf(filesUnder(dir, CPP)));
  assert.ok(profundum.length > 0 && fixture.length > 0, 'no foreign header found');
  clean(foreignIncludeProblems(seraphis, [...profundum, ...fixture], headersOf([...seraphis, ...shared])));
});

test('the processor includes no presentation header (plan §7.3, FR-004)', () => {
  reports(processorProblems([]), /no file/);
  reports(processorProblems(file('processor.cpp', '#include "controller/presentation_service.h"\n')), /presentation_service\.h/);
  reports(processorProblems(file('processor.h', '#  include <presentation/presentation_contract.h>\n')), /contract\.h/);

  clean(processorProblems(filesUnder(`${PLUGIN}/src/processor`, CPP)));
});

test('presentation tests: one never-shown window, no input, no posted message (SC-040)', () => {
  const window = { file: WINDOW_FILE, text: '#include <windows.h>\n' };
  const seeded = (text) => testWindowProblems([window, { file: 'b_test.cpp', text }]);
  reports(testWindowProblems([]), /no file/);
  reports(testWindowProblems(file(WINDOW_FILE, '\n')), /not the one file/);
  reports(testWindowProblems(file(WINDOW_FILE, `${window.text}ShowWindow(h, 1);\n`)), /shows a window/);
  reports(testWindowProblems(file(WINDOW_FILE, `${window.text}auto s = WS_POPUP | WS_VISIBLE;\n`)), /WS_VISIBLE/);
  reports(seeded('#include <windows.h>\n'), /b_test\.cpp: includes the Win32 header/);
  reports(seeded('SendInput(1, &input, sizeof input);\n'), /SendInput/);
  reports(seeded('PostMessageW(h, 0, 0, 0);\n'), /PostMessageW/);
  clean(seeded('int x;  // never SendInput\n'));

  clean(testWindowProblems(presentationTests()));
});

test('presentation tests: only the session class creates a controller or an editor (SC-040, FR-053)', () => {
  const session = { file: SESSION_FILES[0], text: 'c = owned(new ::Seraphis::Controller());\n' };
  reports(sessionProblems([]), /no file/);
  reports(sessionProblems(file(SESSION_FILES[0], '\n')), /no creation found/);
  for (const text of [
    'auto c = owned(new ::Seraphis::Controller());', 'Seraphis::Controller c;', 'std::make_unique<Seraphis::Controller>();',
    'auto* e = new Krate::Plugins::KrateVST3Editor(c, a, b);', 'c->createView("editor");', 'ConnectedPair pair;',
    'Seraphis::Controller::createInstance(nullptr);',
  ]) {
    reports(sessionProblems([session, { file: 'b_test.cpp', text }]), /b_test\.cpp: creates/);
  }
  clean(sessionProblems([session, { file: 'b_test.cpp', text: 'void f(::Seraphis::Controller& c);  // new Controller()\n' }]));

  clean(sessionProblems(presentationTests()));
});

test('no view class outside the headers that the roster test reads (plan §7.3, DS11)', () => {
  const inUi = { file: `${PLUGIN}/src/ui/a.cpp`, text: 'int x;\n' };
  const check = (name, text) => viewClassProblems([inUi, { file: `${PLUGIN}/src/${name}`, text }]);
  reports(viewClassProblems([]), /no file/);
  reports(check('ui/presentation_overlays.cpp', 'class Hidden final : public VSTGUI::CView {};\n'), /overlays\.cpp: Hidden final has/);
  reports(check('ui/presentation_editor.cpp', 'struct Editor::Impl : VSTGUI::CView {};\n'), /editor\.cpp: Editor::Impl has/);
  reports(check('controller/controller.cpp', 'struct Knob : Krate::Plugins::ArcKnob {};\n'), /controller\.cpp: Knob has/);
  reports(check('controller/presentation_provider.h', 'class Box\n    : public Other, public VSTGUI::CViewContainer {\n};\n'), /provider\.h: Box has/);
  reports(check('entry.cpp', 'using namespace VSTGUI;\nclass Box : public CControl {};\n'), /Box has/);
  clean(check('ui/presentation_overlays.h', 'class Shown : public VSTGUI::CView {};\n'));
  clean(check('ui/b.cpp', 'enum class Kind : std::uint8_t { A };\nclass M : public VSTGUI::OptionMenuListenerAdapter {};\nclass CRect;\nx = a ? b : CRect{};\n'));

  clean(viewClassProblems(pluginSources()));
});

test('no product call of raiseSchemaGeneration, rebind or holdDrawer (plan §7.3, FR-046)', () => {
  const header = { file: 'p.h', text: 'void raise();\n' };
  const definition = { file: 'p.cpp', text: 'void P::raise() {}\n' };
  const tests = file('p_test.cpp', 'provider->raise();\nseams.hold = true;\n');
  const hook = (sources, callers = tests) => testHookProblems(sources, callers, 'P', 'raise');
  reports(hook([]), /no file/);
  reports(hook([header, definition, { file: 'q.cpp', text: 'provider_->raise();\n' }]), /q\.cpp: uses raise/);
  reports(hook([header, { file: 'p.cpp', text: `${definition.text}void P::tick() { raise(); }\n` }]), /p\.cpp: uses raise/);
  reports(hook([header]), /0 definitions/);
  reports(hook([header, definition], file('p_test.cpp', '// provider->raise();\n')), /no test calls it/);
  clean(hook([header, definition]));

  const seam = { file: 's.h', text: 'bool hold = false;\n' };
  const reader = { file: 'e.cpp', text: 'if (!seams_->hold) { move(); }\n' };
  const flag = (sources, setters = tests) => testFlagProblems(sources, setters, 'hold');
  reports(flag([]), /no file/);
  reports(flag([seam, { file: 'q.cpp', text: 'seams_->hold = true;\n' }]), /q\.cpp: does more/);
  reports(flag([seam, { file: 'q.cpp', text: 'set(&seams_->hold);\n' }]), /q\.cpp: does more/);
  reports(flag([{ file: 's.h', text: 'bool hold = true;\n' }]), /0 declarations/);
  reports(flag([seam, reader], file('p_test.cpp', '// seams.hold = true;\n')), /no test sets it/);
  clean(flag([seam, reader]));

  const sources = pluginSources();
  const callers = pluginTests();
  clean(testHookProblems(sources, callers, 'PresentationProvider', 'raiseSchemaGeneration'));
  clean(testHookProblems(sources, callers, 'PresentationEditor', 'rebind'));
  clean(testFlagProblems(sources, callers, 'holdDrawer'));
});

test('of the existing tests only the roster case and tests/CMakeLists.txt change (SC-032, FR-057)', () => {
  const text = (other, body) => `TEST_CASE("A") { CHECK(${other}); }\n${ROSTER_HEADING}\nint helper;\n`
    + `TEST_CASE("${ROSTER_CASE}", "[ui]") { CHECK("}"); ${body} }\nTEST_CASE("B") {}\n`;
  const changed = [{ status: 'M', file: ROSTER_FILE }, { status: 'M', file: TESTS_CMAKE }, { status: 'A', file: `${PRESENTATION_TESTS}/a.cpp` }];
  const before = text('a == 1', 'CHECK(three);');
  const check = (now, extra = []) => existingTestProblems([...changed, ...extra], before, now);
  reports(existingTestProblems([], before, before), /changed no file/);
  reports(check(before, [{ status: 'M', file: `${PLUGIN}/tests/unit/other_test.cpp` }]), /changes .*other_test\.cpp/);
  reports(check(before, [{ status: 'D', file: `${PLUGIN}/tests/unit/other_test.cpp` }]), /other_test\.cpp \(D\)/);
  reports(check(text('a == 2', 'CHECK(three);')), /changes outside/);
  reports(check(before.replace('TEST_CASE("B") {}', '')), /changes outside/);
  reports(check(before.replace('int helper;', 'TEST_CASE("New") {}')), /2 cases/);
  reports(check(before.replace(ROSTER_CASE, 'Renamed')), /is not found/);
  clean(check(text('a == 1', 'CHECK(three); CHECK(two);').replace('int helper;', 'int helper2;')));

  clean(existingTestProblems(phaseChanges(), textAt(phaseBase(), ROSTER_FILE), phaseText(ROSTER_FILE)));
});

test('the conformance checks include no Seraphis header (SC-040, FR-059)', () => {
  const headers = [`${PLUGIN}/src/plugin_ids.h`, `${PRESENTATION_TESTS}/presentation_session.h`, `${PRESENTATION_TESTS}/${CHECKS_HEADER}`];
  reports(conformanceIncludeProblems([], headers), /no file/);
  reports(conformanceIncludeProblems(file('a.cpp', '#include "plugin_ids.h"\n'), headers), /plugin_ids\.h/);
  reports(conformanceIncludeProblems(file('a.cpp', '#include "../presentation/presentation_session.h"\n'), headers), /session\.h/);
  clean(conformanceIncludeProblems(file('a.cpp', `#include "${CHECKS_HEADER}"\n#include "presentation/presentation_contract.h"\n`), headers));

  const checks = presentationTests().filter(({ file: name }) => baseName(name).startsWith('presentation_conformance_checks.'));
  assert.equal(checks.length, 2);
  clean(conformanceIncludeProblems(checks, headersOf([...pluginSources(), ...pluginTests()])));
});

test('every declared conformance check is called in a listed test case (plan §7.3, FR-059)', () => {
  const header = CONFORMANCE_CHECKS.map((name) => `void ${name}(const ConformanceHooks& hooks);\n`).join('');
  const calls = CONFORMANCE_CHECKS.map((name) => `${name}(hooks);`).join(' ');
  const cmake = 'target_sources(t PRIVATE\n  unit/a_test.cpp  # b_test.cpp\n)\n';
  const source = (body, name = 'tests/unit/a_test.cpp') => file(name, `TEST_CASE("A }", "[a]") { if (x) { ${body} } }\n`);
  reports(conformanceCallProblems(header, cmake, source(calls, 'tests/unit/b_test.cpp')), /no test case/);
  reports(conformanceCallProblems(header.replace(/^void checkPanel.*\n/m, ''), cmake, source(calls)), /checkPanel is not declared/);
  reports(conformanceCallProblems(`${header}void checkNew(int);\n`, cmake, source(calls)), /checkNew is called in no test case/);
  reports(conformanceCallProblems(header, cmake, source(calls.replace('checkBounds(hooks);', '// checkBounds(hooks);\n'))), /checkBounds is called/);
  reports(conformanceCallProblems(header, cmake, file('tests/unit/a_test.cpp', `TEST_CASE("A") {}\nvoid f() { ${calls} }\n`)), /checkErrors is called/);
  clean(conformanceCallProblems(header, cmake, source(calls)));

  clean(conformanceCallProblems(read(`${PRESENTATION_TESTS}/${CHECKS_HEADER}`), read(TESTS_CMAKE), presentationTests()));
});

// ---- The tests: identifiers, listing, scope --------------------------------------------------------------------------------

test('Appendix A and the listing agree in both directions (SC-040, FR-013)', () => {
  const row = '| 7 | Freeze | `fx.freeze` | `header.fx_freeze`, `fx.fx_freeze` | control |\n';
  const spec = `## Appendix A: x\n\nAll 1 parameters and 2 parameter-bound views, from y.\n\n| VST ID | Title |\n|---|---|\n${row}`;
  const block = (id, parent, related = 'fx.freeze', type = 'control', label = 'Freeze') =>
    `[${id}]\ntype ${type}\nlabel ${label}\nparent ${parent}\nactions highlight\nrelated ${related}\ndefault -\n`;
  const inHeader = block('header.fx_freeze', '-');
  const onPage = block('fx.fx_freeze', 'page.fx');
  const listing = `schemaRevision 1\n${block('page.fx', 'drawer', '-', 'tab', 'FX')}${inHeader}${onPage}`;
  reports(appendixProblems(spec, ''), /no element/);
  reports(appendixProblems(spec.replace(row, ''), listing), /0 different parameters, not 1/);
  reports(appendixProblems(spec.replace(', `fx.fx_freeze`', ''), listing), /1 different views, not 2/);
  reports(appendixProblems(spec, listing.replace(onPage, '')), /fx\.fx_freeze is not in the listing/);
  reports(appendixProblems(spec, listing + block('fx.new', 'page.fx', 'fx.new')), /fx\.new has a parameter and is not/);
  reports(appendixProblems(spec, listing.replace(onPage, block('fx.fx_freeze', '-'))), /fx\.fx_freeze: parent/);
  reports(appendixProblems(spec, listing.replace(onPage, block('fx.fx_freeze', 'page.fx', 'fx.other'))), /fx\.fx_freeze: related/);
  reports(appendixProblems(spec, listing.replace(onPage, block('fx.fx_freeze', 'page.fx', 'fx.freeze', 'popup'))), /fx\.fx_freeze: type/);
  clean(appendixProblems(spec, listing));

  clean(appendixProblems(read(SPEC), committedListing()));
});

test('identifier-review.md covers the listing and Appendix A, every line passed (SC-040, FR-019)', () => {
  const verdict = (i, word = 'passed', reason = 'reason') => `| ${i} | item | ${word} | ${reason} |\n`;
  const elementRow = (id, word = 'passed') => `| 1 | \`${id}\` | tab | \`drawer\` | - | ${word} |\n`;
  const parameterRow = (id, word = 'passed') => `| 1 | \`${id}\` | 200 | Title | ${word} |\n`;
  const review = `## Verdicts\n\n| Line | Item |\n|---|---|\n${[1, 2, 3, 4, 5, 6, 7, 8].map((i) => verdict(i)).join('')}\n`
    + `## The 2 element identifiers\n\n${elementRow('page.a')}${elementRow('page.b')}\n## The 1 parameter IDs\n\n${parameterRow('fx.a')}`;
  const check = (text) => reviewProblems(text, ['page.a', 'page.b'], ['fx.a']);
  reports(reviewProblems(review, [], ['fx.a']), /no identifier/);
  reports(check(review.replace(elementRow('page.b'), '')), /page\.b is not reviewed/);
  reports(check(review.replace(elementRow('page.b'), elementRow('page.a'))), /page\.a is reviewed twice/);
  reports(check(review.replace(elementRow('page.b'), elementRow('page.b', 'failed'))), /page\.b: failed/);
  reports(check(review.replace('fx.a', 'fx.gone')), /fx\.gone is reviewed and does not exist/);
  reports(check(review.replace(verdict(3), verdict(3, 'failed'))), /line 3: failed/);
  reports(check(review.replace(verdict(8), '')), /line 8: no verdict/);
  reports(check(review.replace(verdict(5), verdict(5, 'passed', ''))), /line 5: no reason/);
  clean(check(review));

  clean(reviewProblems(read(REVIEW), [...listingElements(committedListing()).keys()], appendixA(read(SPEC)).parameters));
});

test('v1.lock.json has no diff (SC-040, FR-054)', () => {
  reports(unchangedProblems([], [LOCK]), /changed no file/);
  reports(unchangedProblems([{ status: 'M', file: LOCK }], [LOCK]), /v1\.lock\.json/);

  assert.ok(fs.existsSync(path.join(REPO_ROOT, LOCK)), `${LOCK} is missing`);
  clean(unchangedProblems(phaseChanges(), [LOCK]));
});

test('the listing files: r1 to rN, and none changes after the closing commit (SC-040, FR-018)', () => {
  const listing = (n) => `${LISTING_DIR}/presentation-schema.r${n}.txt`;
  const commit = (id, ...changes) => ({ id, changes: changes.map(([status, name]) => ({ status, file: name })) });

  reports(fileSetProblems([], 1), /r1\.txt is missing/);
  reports(fileSetProblems([listing(1), listing(2)], 1), /r2\.txt is surplus/);
  reports(fileSetProblems([listing(1)], NaN), /no declared/);

  reports(historyProblems([], NaN), /no listing/);
  reports(historyProblems([commit('edit', ['M', listing(1)])], 1), /edit: M/);
  reports(historyProblems([commit('edit', ['M', listing(1)], ['A', listing(2)])], 1), /edit: M/);
  reports(historyProblems([commit('remove', ['D', listing(1)])], 1), /remove: D/);
  reports(historyProblems([commit('skip', ['A', listing(3)])], 1), /skip: does not add exactly revision 2/);
  reports(historyProblems([commit('two', ['A', listing(2)], ['A', listing(3)])], 1), /two: does not add exactly revision 2/);
  clean(historyProblems([commit('next', ['A', listing(2)]), commit('other', ['M', 'a.txt']), commit('third', ['A', listing(3)])], 1));

  assert.equal(isClosingReport('**Overall status: AWAITING MAIN-LOOP LANES.** Not COMPLETE.'), false);
  assert.equal(isClosingReport('Overall status: INCOMPLETE'), false);
  assert.equal(isClosingReport('Overall status: **COMPLETE_PENDING_CI**'), true);

  const declared = Number(/\bkPresentationSchemaRevision\s*=\s*(\d+)/
    .exec(mask(read(`${PLUGIN}/src/controller/presentation_schema.h`)))?.[1] ?? NaN);
  clean(fileSetProblems(fs.readdirSync(path.join(REPO_ROOT, LISTING_DIR)), declared));
  const closing = closingCommit();
  if (closing !== null) {
    const atClosing = lines(git('ls-tree', '--name-only', closing, '--', `${LISTING_DIR}/`)).filter(isListing);
    clean(historyProblems(commitsOf(`${closing}..HEAD`, LISTING_DIR), Math.max(0, ...atClosing.map(revisionOf))));
  }
});

test('the scope: three rules over the diff and the commits of the phase (SC-034, PD13)', () => {
  // The whole diff holds what the commits hold.
  const check = (subject, ...files) => {
    const changes = files.map((name) => ({ status: 'M', file: name }));
    return scopeProblems(changes, [{ id: 'c1', subject, changes }]);
  };
  const drawer = `${PLUGIN}/src/ui/drawer_container.cpp`;
  reports(scopeProblems([], []), /changed no file/);
  // PD13's four seeded negatives.
  reports(check('fix(seraphis): drawer', drawer), /rule 1: .*drawer_container\.cpp/);
  reports(check('fix(seraphis): drawer', drawer), /rule 3: .*drawer_container\.cpp/);
  reports(check('fix: shared view', 'plugins/shared/src/ui/a.h'), /rule 1: .*shared/);
  reports(check('fix(krate-demo): cli', `${APP}src/cli/run.ts`), /rule 2: .*cli/);
  reports(check('feat(krate-demo): engine (phase 16)', `${APP}src/engine/a.ts`), /rule 3: .*engine/);
  // A subject that names a phase excuses no more than the rules say.
  reports(check('feat(seraphis): panel (phase 13)', drawer), /rule 1/);
  reports(check('docs: phase 16', 'dsp/a.h'), /rule 1/);
  reports(check('feat: phases 13 and 16', `${APP}src/cli/run.ts`), /rule 2/);
  reports(check('docs: notes', SPEC), /rule 3/);
  reports(check('docs: phase 130', SPEC), /rule 3/);
  clean(check('feat(krate-demo): guide (phase 16)', `${APP}src/cli/run.ts`, 'specs/krate-demo-phase16/spec.md'));
  clean(check('docs(krate-demo): phases 14 and 15 recorded', `${APP}src/cli/run.ts`));
  clean(check('feat(seraphis): presentation API (phase 13)', `${PLUGIN}/src/ui/presentation_editor.cpp`, `${APP}src/engine/a.ts`, `${APP}tests/a.ts`));

  assert.deepEqual(untrackedAtStart('```\n?? macos.txt\n```\n'), ['macos.txt']);
  clean(scopeProblems(phaseChanges(), phaseCommits()));
});

// ---- The tests: the documents of T081 ----------------------------------------------------------------------------------------

test('documents: each "Proved by" row of FR-054 names an existing Seraphis case (SC-040, FR-054)', () => {
  const plan = '**`presentation-api.md`** (FR-054): names.\n\n| Row | Case | SC |\n|---|---|---|\n| FR-010 to FR-011 | `Seraphis_A` | SC-001 |\n'
    + '| FR-020 | `Seraphis_A`, `Seraphis_B` | SC-001, SC-002 |\n\n---\n';
  const contract = (a, b = 'case `Seraphis_A`, SC-001; case `Seraphis_B`, SC-002') =>
    `## Proved by\n\n| FR-010 | rule | ${a} |\n| FR-011 | rule | ${a} |\n| FR-020 | rule | ${b} |\n\n## Next\n`;
  const good = 'case `Profundum_A`, SC-009; Phase 13 case `Seraphis_A` (why), evidence `a_test.cpp`, SC-001';
  const check = (text, cases = ['Seraphis_A', 'Seraphis_B']) => provedByProblems(text, plan, cases);
  reports(provedByProblems(contract(good), '', []), /no table/);
  reports(check(contract(good).replace('| FR-011 |', '| FR-012 |')), /FR-011: no row/);
  reports(check(contract('case `Profundum_A`, SC-001')), /FR-010: does not name Seraphis_A/);
  reports(check(contract('case `Seraphis_A`; case `Profundum_A`, SC-001')), /FR-010: Seraphis_A without SC-001/);
  reports(check(contract(good, 'case `Seraphis_A`, SC-001')), /FR-020: does not name Seraphis_B/);
  reports(check(contract(good), ['Seraphis_B']), /FR-010: there is no case Seraphis_A/);
  clean(check(contract(good)));

  clean(provedByProblems(read(CONTRACT), read(PLAN), pluginTests().flatMap(({ text }) => caseNamesOf(text))));
});

test('documents: the contract changes only in its proofs and names SC-008 for the panel (FR-054)', () => {
  const base = `# API\n\nrule\n\n${PANEL_ITEM}: \`expand\`;\n  Phase 13 covers it.\n- Next\n\n## Proved by\n\n| a |\n\n## End\n`;
  const good = base.replace('covers it.', `covers it. ${PANEL_PROOF.replace('SC-008 of', 'SC-008\n  of')}`).replace('| a |', '| a, b |');
  reports(contractProblems(base, base), /lacks "On Seraphis/);
  reports(contractProblems(good.replace('Phase 13 covers', 'Phase 13 proves'), base), /was rewritten/);
  reports(contractProblems(good.replace('\nrule\n', '\nnew rule\n'), base), /outside its proofs/);
  clean(contractProblems(good, base));

  clean(contractProblems(phaseText(CONTRACT), textAt(phaseBase(), CONTRACT)));
});

test('documents: CLAUDE.md has the amended roster and the presentation section (FR-056, FR-057)', () => {
  const roster = `### The custom-view roster is CLOSED\n\nExactly three, plus exactly two with ${OPTION}: PresentationHighlightView,\nPresentationTooltipView.\n\n`;
  const presentation = `## Presentation API (${OPTION})\n\nsrc/controller/presentation_*, src/ui/presentation_*, tests/unit/presentation/. All menus, the zoom\n`
    + 'menu and the right-click menu too, are drawn in the frame. An edit reaches the host once. A changed element needs a table row.\n'
    + `Raise schemaRevision and add presentation-schema.r2.txt. node ${PHASE_DIR}/evidence/test-profile.mjs node tools/run-gate.js seraphis_tests\n\n`;
  const good = `# S\n\n${roster}${presentation}## End\n`;
  reports(claudeProblems(good.replace(roster, '')), /roster section lacks .*exactly two/);
  reports(claudeProblems(good.replace('PresentationTooltipView', '')), /roster section lacks PresentationTooltipView/);
  reports(claudeProblems(good.replace(presentation, '')), /presentation section lacks KRATE_PRESENTATION_API/);
  reports(claudeProblems(good.replace('table row', 'row')), /presentation section lacks .*table row/);
  reports(claudeProblems(good.replace('host once', 'host')), /presentation section lacks .*reaches the host once/);
  clean(claudeProblems(good));

  clean(claudeProblems(read(`${PLUGIN}/CLAUDE.md`)));
});

test('documents: the roadmap has the Phase 18 line and the note on page selection (FR-061, FR-062)', () => {
  const base = `${SELECTION_ITEM} the path. It sets no\n  parameter.\n- Other\n\n### Phase 18: Onboarding\n\n- A\n- B\n\n### Phase 19: Rollout\n`;
  const note = ` On Seraphis, \`select\` changes only the page and\n  does not open the drawer (DS7, ${SPEC}).`;
  const line = `- The parameter IDs come from Appendix A of \`${SPEC}\`, the pages are ${PAGE_IDS.join(', ')}.\n`;
  const good = base.replace('parameter.\n', `parameter.${note}\n`).replace('- B\n', `- B\n${line}`);
  reports(roadmapProblems(good.replace(line, ''), base), /Phase 18: the added line lacks Appendix A/);
  reports(roadmapProblems(good.replace('page.fx', 'page.effects'), base), /Phase 18: the added line lacks page\.fx/);
  reports(roadmapProblems(good.replace('- A\n', '- C\n'), base), /Phase 18: the existing text was changed/);
  reports(roadmapProblems(good.replace(note, ''), base), /the note lacks Seraphis/);
  reports(roadmapProblems(good.replace('It sets no', 'It changes no'), base), /the existing line was changed/);
  clean(roadmapProblems(good, base));

  clean(roadmapProblems(phaseText(ROADMAP), textAt(phaseBase(), ROADMAP)));
});

test('documents: every statement is in compliance-statements.md, and word for word in compliance.md (FR-055, FR-060)', () => {
  const all = DEMANDED_STATEMENTS.map(([, text]) => `- ${text}\n`);
  for (const [i, [name]] of DEMANDED_STATEMENTS.entries()) {
    assert.deepEqual(statementProblems(all.filter((_, j) => j !== i).join('')), [`no statement on ${name}`]);
  }
  clean(statementProblems(`# Statements\n\n${all.join('')}`));

  reports(complianceProblems('# C\n', '# Statements\n'), /no statement/);
  reports(complianceProblems('# C\n\nDS7 departs.\n', '- DS7 departs from :1370.\n'), /does not hold "DS7 departs from :1370\."/);
  clean(complianceProblems('# C\n\n1. DS7 departs\n   from :1370.\n', '# Statements\n\n- DS7 departs from\n  :1370.\n'));

  assert.ok(fs.existsSync(path.join(REPO_ROOT, STATEMENTS)), `${STATEMENTS} is missing`);
  const statements = read(STATEMENTS);
  clean(statementProblems(statements));
  if (fs.existsSync(path.join(REPO_ROOT, COMPLIANCE))) clean(complianceProblems(read(COMPLIANCE), statements));
});
