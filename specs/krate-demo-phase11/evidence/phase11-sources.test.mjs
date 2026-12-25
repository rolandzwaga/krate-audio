// The source and document checks of Krate Demo Phase 11 (specs/krate-demo-phase11 tasks.md T080): SC-030, the source
// halves of SC-020 and SC-035, and rules 1 to 3 of plan §7.3.
// Run: node --test specs/krate-demo-phase11/evidence/phase11-sources.test.mjs
//
// One test per rule. A rule is a function over text, file lists or a history that returns the problems it finds. Each
// test calls it first on seeded negatives, which must be reported, and then on the tree, which must have none. A rule
// that has nothing to look at reports that as a problem. "The phase" is the diff from the phase base (records/start.md)
// to the commit that adds the closing verdict to compliance.md, or to the working tree while that commit does not exist.
// Reads files and runs git and the lock manifest's own test; writes nothing.
import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { phaseBase, REPO_ROOT } from './lane-common.mjs';

const PLUGIN = 'plugins/profundum';
const PRESENTATION_TESTS = `${PLUGIN}/tests/unit/presentation`;
const LISTING_DIR = `${PLUGIN}/tests/data`;
const FIXTURE = 'apps/krate-demo/fixture-plugin';
const SPEC = 'specs/krate-demo-phase11/spec.md';
const COMPLIANCE = 'specs/krate-demo-phase11/compliance.md';
const REVIEW = 'specs/krate-demo-phase11/evidence/identifier-review.md';
const CONTRACT = 'specs/krate-demo/contracts/presentation-api.md';
const LOCK = 'apps/krate-demo/contracts/presentation/v1.lock.json';
const LOCK_TEST = 'apps/krate-demo/contracts/presentation/lock.test.mjs';

const WINDOW_FILE = 'presentation_test_window.cpp';
const SESSION_FILES = ['presentation_session.cpp', 'presentation_session.h'];
const CHECKS_HEADER = 'presentation_conformance_checks.h';
const CONFORMANCE_CHECKS = [
  'checkDiscovery', 'checkErrors', 'checkBounds', 'checkStateEqualsViews', 'checkEventRules', 'checkLifecycle',
];
const REVIEW_LINES = 8;

// ---- Reading ----------------------------------------------------------------------------------------------------

const read = (rel) => fs.readFileSync(path.join(REPO_ROOT, rel), 'utf8').replaceAll('\r\n', '\n');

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

const isClosingReport = (text) => /overall status\W*COMPLETE/i.test(text);

// The commit that adds the closing verdict to compliance.md, or null.
function closingCommit() {
  return lines(git('log', '--reverse', '--diff-filter=AM', '--format=%H', '--', COMPLIANCE))
    .find((commit) => isClosingReport(git('show', `${commit}:${COMPLIANCE}`))) ?? null;
}

// What the phase changed: [{ status, file }].
function phaseChanges() {
  const closing = closingCommit();
  const diff = ['diff', '--no-renames', '--name-status', phaseBase()];
  if (closing !== null) return changesOf(git(...diff, closing));
  const untracked = lines(git('ls-files', '--others', '--exclude-standard'));
  return [...changesOf(git(...diff)), ...untracked.map((file) => ({ status: 'A', file }))];
}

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

function testCaseBodies(text) {
  const code = mask(text, { strings: true });
  return [...code.matchAll(/\bTEST_CASE\s*\(/g)].map((m) => {
    const body = code.indexOf('{', afterClosing(code, m.index + m[0].length - 1, ')'));
    return body < 0 ? '' : code.slice(body, afterClosing(code, body, '}'));
  });
}

// ---- Rules over sources -------------------------------------------------------------------------------------------

// Runs `rule(file, text)` over the files. Nothing to look at is itself a problem.
function overFiles(files, rule) {
  if (files.length === 0) return ['no file to check'];
  return files.flatMap(({ file, text }) => rule(file, text).map((problem) => `${file}: ${problem}`));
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

const guardedSourceProblems = (files) => overFiles(files, (_file, text) => {
  const code = mask(text, { strings: true });
  const problems = includesOf(text).filter(isWin32Include).map((include) => `includes the Win32 header ${include}`);
  problems.push(...new Set([...code.matchAll(WIN32_TYPE)].map((m) => `names ${m[0]}`)));
  if (callsPlatformTooltip(code)) problems.push('calls IPlatformFrame::showTooltip');
  if (/\bsetupGenericOptionMenu\s*\(\s*(?:false|0)\b/.test(code)) problems.push('calls setupGenericOptionMenu(false)');
  return problems;
});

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

// Every way the Profundum tests have to make a controller or an editor: new, make_unique and the like, a variable,
// the class factory, createView, and the shared helpers and fixtures that make one of their own.
const MAKES_CONTROLLER_OR_EDITOR = [
  /\bnew\s+(?:::)?(?:\w+::)*(?:Controller|KrateVST3Editor|VST3Editor|HeadlessEditor)\b/,
  /\bmake_(?:unique|shared|owned)\s*<\s*(?:::)?(?:\w+::)*(?:Controller|KrateVST3Editor|VST3Editor|HeadlessEditor)\s*>/,
  /\b(?:Controller|KrateVST3Editor|VST3Editor|HeadlessEditor)\s+\w+\s*[;({=]/,
  /\bController::createInstance\b/, /\bcreateView\s*\(/,
  /\b(?:ControllerFixture|ConnectedPair|openEditorAndCountSharedViews|exerciseEditorZoom)\b/,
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

function fixtureIncludeProblems(files, fixtureHeaders) {
  if (fixtureHeaders.length === 0) return ['no fixture header to look for'];
  return overFiles(files, (_file, text) => includesOf(text)
    .filter((include) => include.includes('fixture-plugin') || fixtureHeaders.includes(baseName(include)))
    .map((include) => `includes the fixture plugin's ${include}`));
}

function sharedFileProblems(changes) {
  if (changes.length === 0) return ['the phase changed no file'];
  return changes.filter(({ status, file }) => status === 'A' && /^(?:plugins\/shared\/src|tests\/test_helpers)\//.test(file))
    .map(({ file }) => `the phase adds ${file}`);
}

function unchangedProblems(changes, files) {
  if (changes.length === 0) return ['the phase changed no file'];
  return changes.filter(({ file }) => files.includes(file)).map(({ file }) => `the phase changes ${file}`);
}

const processorProblems = (files) => overFiles(files, (_file, text) => includesOf(text)
  .filter((include) => /presentation/i.test(include)).map((include) => `includes ${include}`));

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

// ---- Rules over the conformance checks ------------------------------------------------------------------------------

// `profundumHeaders`: the paths of every header under plugins/profundum. An include is Profundum's when it is the end of
// one of them.
const conformanceIncludeProblems = (files, profundumHeaders) => overFiles(files, (_file, text) => includesOf(text)
  .map((include) => include.replace(/^(?:\.\.?\/)+/, ''))
  .filter((include) => include !== CHECKS_HEADER && profundumHeaders.some((header) => `/${header}`.endsWith(`/${include}`)))
  .map((include) => `includes Profundum's ${include}`));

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

// ---- Rules over documents -------------------------------------------------------------------------------------------

// The text from the line that starts with `from` to the next one that matches `to`.
function section(text, from, to) {
  const start = text.search(from);
  if (start < 0) return '';
  const rest = text.slice(start + 1);
  const end = rest.search(to);
  return end < 0 ? rest : rest.slice(0, end);
}

// FR-047's table as a map: contract row -> its SC numbers.
function assignedRows(spec) {
  const rows = new Map();
  for (const m of section(spec, /^- \*\*FR-047\.\*\*/m, /^- \*\*FR-/m).matchAll(/^ *\| *(FR-[^|]*)\| *(SC-[^|]*)\|$/gm)) {
    for (const fr of m[1].match(/FR-\d{3}/g)) rows.set(fr, m[2].match(/SC-\d{3}/g));
  }
  return rows;
}

function provedByProblems(contract, spec, caseNames) {
  const assigned = assignedRows(spec);
  if (assigned.size === 0) return ['FR-047 has no table'];
  const table = section(contract, /^## Proved by$/m, /^## /m);
  return [...assigned].flatMap(([fr, criteria]) => {
    const row = table.split('\n').find((line) => line.startsWith(`| ${fr} |`));
    if (row === undefined) return [`${fr}: no row`];
    const provedBy = row.split('|').at(-2);
    const named = provedBy.match(/\b(?:Profundum|KrateDemoFixture)_\w+/g) ?? [];
    return [
      ...(named.some((name) => name.startsWith('Profundum_')) ? [] : [`${fr}: names no Profundum case`]),
      ...named.filter((name) => !caseNames.includes(name)).map((name) => `${fr}: there is no case ${name}`),
      ...criteria.filter((sc) => !provedBy.includes(sc)).map((sc) => `${fr}: does not name ${sc}`),
    ];
  });
}

function lockTestProblems({ status, stdout }) {
  const passed = Number(/^# pass (\d+)$/m.exec(stdout)?.[1] ?? 0);
  if (status !== 0) return [`the lock test exits ${status}`];
  return passed > 0 ? [] : ['the lock test ran no test'];
}

const listingIds = (listing) => [...listing.matchAll(/^\[(.+)\]$/gm)].map((m) => m[1]);

function reviewProblems(review, listing) {
  const inListing = listingIds(listing);
  if (inListing.length === 0) return ['the listing has no identifier'];
  const block = /^```\w*\n([\s\S]*?)^```$/m.exec(section(review, /^## The \d+ identifiers$/m, /^## /m));
  const reviewed = lines(block?.[1] ?? '');
  const verdicts = [...section(review, /^## Verdicts$/m, /^## /m).matchAll(/^\| *(\d+) *\|[^|]*\| *([^|]*?) *\|/gm)];
  const problems = [
    ...inListing.filter((id) => !reviewed.includes(id)).map((id) => `${id} is not reviewed`),
    ...reviewed.filter((id) => !inListing.includes(id)).map((id) => `${id} is not in the listing`),
    ...reviewed.filter((id, i) => reviewed.indexOf(id) !== i).map((id) => `${id} is reviewed twice`),
  ];
  for (let line = 1; line <= REVIEW_LINES; ++line) {
    const found = verdicts.filter((m) => Number(m[1]) === line).map((m) => m[2]);
    if (found.length !== 1 || found[0] !== 'passed') {
      problems.push(`checklist line ${line}: ${found.join(', ') || 'no verdict'}`);
    }
  }
  return problems;
}

const claudeProblems = (text) => (text.includes('KRATE_PRESENTATION_API') ? [] : ['does not name KRATE_PRESENTATION_API']);

// ---- Rules over the listing -------------------------------------------------------------------------------------------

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

// `commits`: those after the closing commit, oldest first, [{ id, changes: [{ status, file }] }]. `revision`: the
// highest one at the closing commit.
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

function listingHistory(closing) {
  const log = git('log', '--reverse', '--topo-order', '--no-renames', '--name-status', '--format=%x00%H',
    `${closing}..HEAD`, '--', LISTING_DIR);
  return log.split('\0').slice(1).map((entry) => {
    const [id, ...changes] = lines(entry);
    return { id, changes: changesOf(changes.join('\n')) };
  });
}

// ---- The tests ----------------------------------------------------------------------------------------------------------

const reports = (problems, pattern) => assert.ok(problems.some((p) => pattern.test(p)), `not reported: ${pattern}\n${problems.join('\n')}`);
const clean = (problems) => assert.deepEqual(problems, []);
const file = (name, text) => [{ file: name, text }];

const CPP = /\.(?:h|cpp)$/;
const presentationTests = () => filesUnder(PRESENTATION_TESTS, CPP);
const pluginSources = () => filesUnder(`${PLUGIN}/src`, CPP);

test('guarded sources: no Win32 header or type, no platform tooltip, no setupGenericOptionMenu(false) (SC-030, FR-006)', () => {
  reports(guardedSourceProblems([]), /no file/);
  reports(guardedSourceProblems(file('a.cpp', '#include <Windows.h>\n')), /Win32 header Windows\.h/);
  reports(guardedSourceProblems(file('a.cpp', '#include "vstgui/lib/platform/win32/win32frame.h"\n')), /Win32 header/);
  reports(guardedSourceProblems(file('a.cpp', 'void f(HWND window);\n')), /names HWND/);
  reports(guardedSourceProblems(file('a.cpp', 'frame->getPlatformFrame()->showTooltip(area);\n')), /showTooltip/);
  reports(guardedSourceProblems(file('a.cpp', 'p->showTooltip(CRect(0, 0, 1, 1), text);\n')), /showTooltip/);
  reports(guardedSourceProblems(file('a.cpp', 'p->setupGenericOptionMenu( false );\n')), /setupGenericOptionMenu/);
  clean(guardedSourceProblems(file('a.cpp', '// HWND\neditor_->showTooltip(row);\np->setupGenericOptionMenu(true, &t);\n')));

  const guarded = [...filesUnder(`${PLUGIN}/src/controller`, CPP), ...filesUnder(`${PLUGIN}/src/ui`, CPP)]
    .filter(({ text }) => text.includes('KRATE_PRESENTATION_API'));
  clean(guardedSourceProblems(guarded));
});

test('presentation tests: one never-shown window, no input, no posted message (SC-030)', () => {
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

test('presentation tests: only the session class creates a controller or an editor (SC-030, FR-056)', () => {
  const session = { file: SESSION_FILES[0], text: 'c = owned(new ::Profundum::Controller());\n' };
  reports(sessionProblems([]), /no file/);
  reports(sessionProblems(file(SESSION_FILES[0], '\n')), /no creation found/);
  for (const text of [
    'auto c = owned(new ::Profundum::Controller());', 'Profundum::Controller c;', 'ControllerFixture f;',
    'HeadlessEditor editor(c);', 'std::make_unique<HeadlessEditor>(c);', 'auto* e = new Krate::Plugins::KrateVST3Editor(c, a, b);',
    'c->createView("editor");',
  ]) {
    reports(sessionProblems([session, { file: 'b_test.cpp', text }]), /b_test\.cpp: creates/);
  }
  clean(sessionProblems([session, { file: 'b_test.cpp', text: 'void f(::Profundum::Controller& c);  // new Controller()\n' }]));

  clean(sessionProblems(presentationTests()));
});

test('Profundum includes no header of the fixture plugin (SC-030, FR-003)', () => {
  const headers = ['fixture_overlays.h'];
  reports(fixtureIncludeProblems([], headers), /no file/);
  reports(fixtureIncludeProblems(file('a.cpp', 'int x;\n'), []), /no fixture header/);
  reports(fixtureIncludeProblems(file('a.cpp', '#include "fixture_overlays.h"\n'), headers), /fixture_overlays\.h/);
  reports(fixtureIncludeProblems(file('a.cpp', '#include "../fixture-plugin/src/x.h"\n'), headers), /x\.h/);

  const profundum = [...pluginSources(), ...filesUnder(`${PLUGIN}/tests`, CPP)];
  clean(fixtureIncludeProblems(profundum, filesUnder(FIXTURE, /\.h$/).map((header) => baseName(header.file))));
});

test('the phase adds no file to plugins/shared/src or tests/test_helpers (SC-030)', () => {
  reports(sharedFileProblems([]), /changed no file/);
  reports(sharedFileProblems([{ status: 'A', file: 'plugins/shared/src/presentation/base.h' }]), /base\.h/);
  reports(sharedFileProblems([{ status: 'A', file: 'tests/test_helpers/probe.h' }]), /probe\.h/);

  clean(sharedFileProblems(phaseChanges()));
});

test('each "Proved by" row of FR-047 names an existing Profundum case (SC-030, FR-047)', () => {
  const spec = '- **FR-047.** Rows:\n\n  | Row | By |\n  |---|---|\n  | FR-011, FR-048 | SC-004 |\n\n- **FR-048.** Next.\n';
  const contract = (cell, other = cell) => `## Proved by\n\n| FR-011 | rule | ${cell} |\n| FR-048 | rule | ${other} |\n\n## Next\n`;
  const good = 'Phase 11: `Profundum_A`, SC-004';
  const cases = ['Profundum_A', 'KrateDemoFixture_B'];
  reports(provedByProblems(contract(good), '', cases), /no table/);
  reports(provedByProblems(contract(good).replace('| FR-048 |', '| FR-049 |'), spec, cases), /FR-048: no row/);
  reports(provedByProblems(contract('Phase 11; `KrateDemoFixture_B`, SC-004', good), spec, cases), /FR-011: names no Profundum case/);
  reports(provedByProblems(contract(good, '`Profundum_Gone`, SC-004'), spec, cases), /FR-048: there is no case Profundum_Gone/);
  reports(provedByProblems(contract(good, '`Profundum_A`'), spec, cases), /FR-048: does not name SC-004/);
  clean(provedByProblems(contract(good), spec, cases));

  const tests = [...filesUnder(`${PLUGIN}/tests`, /\.cpp$/), ...filesUnder(`${FIXTURE}/tests`, /\.cpp$/)];
  clean(provedByProblems(read(CONTRACT), read(SPEC), tests.flatMap(({ text }) => caseNamesOf(text))));
});

test('v1.lock.json is unchanged and its own test passes (SC-030)', () => {
  reports(unchangedProblems([], [LOCK]), /changed no file/);
  reports(unchangedProblems([{ status: 'M', file: LOCK }], [LOCK]), /v1\.lock\.json/);
  reports(lockTestProblems({ status: 1, stdout: '# pass 3\n' }), /exits 1/);
  reports(lockTestProblems({ status: 0, stdout: '# pass 0\n' }), /no test/);

  assert.ok(fs.existsSync(path.join(REPO_ROOT, LOCK)), `${LOCK} is missing`);
  clean(unchangedProblems(phaseChanges(), [LOCK]));
  const { NODE_TEST_CONTEXT: _parent, ...env } = process.env;  // without this the child run reports to this one
  clean(lockTestProblems(spawnSync(process.execPath, ['--test', '--test-reporter=tap', LOCK_TEST],
    { cwd: REPO_ROOT, encoding: 'utf8', env })));
});

test('identifier-review.md covers the listing, every checklist line passed (SC-030, FR-055)', () => {
  const listing = 'schemaRevision 1\n[page.main]\ntype tab\n[the_mass.core_depth]\ntype control\n';
  const row = (i, verdict = 'passed') => `| ${i} | item | ${verdict} | reason |\n`;
  const review = (ids, rows = [1, 2, 3, 4, 5, 6, 7, 8].map((i) => row(i)).join('')) =>
    `## Verdicts\n\n| Line | Item | Verdict | Reason |\n|---|---|---|---|\n${rows}\n## The 2 identifiers\n\n\`\`\`text\n${ids.join('\n')}\n\`\`\`\n`;
  const ids = ['page.main', 'the_mass.core_depth'];
  reports(reviewProblems(review(ids), ''), /no identifier/);
  reports(reviewProblems(review(['page.main']), listing), /core_depth is not reviewed/);
  reports(reviewProblems(review([...ids, 'page.gone']), listing), /page\.gone is not in the listing/);
  reports(reviewProblems(review([...ids, 'page.main']), listing), /reviewed twice/);
  reports(reviewProblems(review(ids).replace(row(3), row(3, 'failed')), listing), /line 3: failed/);
  reports(reviewProblems(review(ids).replace(row(8), ''), listing), /line 8: no verdict/);
  clean(reviewProblems(review(ids), listing));

  clean(reviewProblems(read(REVIEW), read(`${LISTING_DIR}/presentation-schema.r1.txt`)));
});

test('CLAUDE.md names the option; MANUAL.md and CHANGELOG.md are unchanged (SC-030, FR-050)', () => {
  const documents = [`${PLUGIN}/MANUAL.md`, `${PLUGIN}/CHANGELOG.md`];
  reports(claudeProblems('# Profundum\n'), /KRATE_PRESENTATION_API/);
  for (const document of documents) reports(unchangedProblems([{ status: 'M', file: document }], documents), /the phase changes/);

  for (const document of documents) assert.ok(fs.existsSync(path.join(REPO_ROOT, document)), `${document} is missing`);
  clean(unchangedProblems(phaseChanges(), documents));
  clean(claudeProblems(read(`${PLUGIN}/CLAUDE.md`)));
});

test('the conformance checks include no Profundum header (SC-030, FR-051)', () => {
  const headers = [`${PLUGIN}/src/plugin_ids.h`, `${PRESENTATION_TESTS}/presentation_session.h`, `${PRESENTATION_TESTS}/${CHECKS_HEADER}`];
  reports(conformanceIncludeProblems([], headers), /no file/);
  reports(conformanceIncludeProblems(file('a.cpp', '#include "plugin_ids.h"\n'), headers), /plugin_ids\.h/);
  reports(conformanceIncludeProblems(file('a.cpp', '#include "../presentation/presentation_session.h"\n'), headers), /session\.h/);
  clean(conformanceIncludeProblems(file('a.cpp', `#include "${CHECKS_HEADER}"\n#include "presentation/presentation_contract.h"\n`), headers));

  const checks = presentationTests().filter(({ file: name }) => baseName(name).startsWith('presentation_conformance_checks.'));
  assert.equal(checks.length, 2);
  const profundumHeaders = [...pluginSources(), ...filesUnder(`${PLUGIN}/tests`, CPP)]
    .map((source) => source.file).filter((name) => name.endsWith('.h'));
  clean(conformanceIncludeProblems(checks, profundumHeaders));
});

test('the listing files: r1 to rN, and none changes after the closing commit (SC-030, FR-017)', () => {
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
    clean(historyProblems(listingHistory(closing), Math.max(0, ...atClosing.map(revisionOf))));
  }
});

test('the processor includes no presentation header (plan §7.3 rule 1, SC-020)', () => {
  reports(processorProblems([]), /no file/);
  reports(processorProblems(file('processor.cpp', '#include "controller/presentation_service.h"\n')), /presentation_service\.h/);
  reports(processorProblems(file('processor.h', '#  include <presentation/presentation_contract.h>\n')), /contract\.h/);

  clean(processorProblems(filesUnder(`${PLUGIN}/src/processor`, CPP)));
});

test('raiseSchemaGeneration and rebind have no product call (plan §7.3 rule 2, SC-035)', () => {
  const header = { file: 'p.h', text: 'void raise();\n' };
  const definition = { file: 'p.cpp', text: 'void P::raise() {}\n' };
  const tests = file('p_test.cpp', 'provider->raise();\n');
  const check = (sources, callers = tests) => testHookProblems(sources, callers, 'P', 'raise');
  reports(check([]), /no file/);
  reports(check([header, definition, { file: 'q.cpp', text: 'provider_->raise();\n' }]), /q\.cpp: uses raise/);
  reports(check([header, { file: 'p.cpp', text: `${definition.text}void P::tick() { raise(); }\n` }]), /p\.cpp: uses raise/);
  reports(check([header]), /0 definitions/);
  reports(check([header, definition], file('p_test.cpp', '// provider->raise();\n')), /no test calls it/);
  clean(check([header, definition]));

  const sources = pluginSources();
  const callers = filesUnder(`${PLUGIN}/tests`, CPP);
  clean(testHookProblems(sources, callers, 'PresentationProvider', 'raiseSchemaGeneration'));
  clean(testHookProblems(sources, callers, 'PresentationEditor', 'rebind'));
});

test('every declared conformance check is called in a listed test case (plan §7.3 rule 3, FR-051)', () => {
  const header = CONFORMANCE_CHECKS.map((name) => `void ${name}(const ConformanceHooks& hooks);\n`).join('');
  const calls = CONFORMANCE_CHECKS.map((name) => `${name}(hooks);`).join(' ');
  const cmake = 'target_sources(t PRIVATE\n  unit/a_test.cpp  # b_test.cpp\n)\n';
  const source = (body, name = 'tests/unit/a_test.cpp') => file(name, `TEST_CASE("A }", "[a]") { if (x) { ${body} } }\n`);
  reports(conformanceCallProblems(header, cmake, source(calls, 'tests/unit/b_test.cpp')), /no test case/);
  reports(conformanceCallProblems(header.replace(/^void checkDiscovery.*\n/, ''), cmake, source(calls)), /checkDiscovery is not declared/);
  reports(conformanceCallProblems(`${header}void checkNew(int);\n`, cmake, source(calls)), /checkNew is called in no test case/);
  reports(conformanceCallProblems(header, cmake, source(calls.replace('checkBounds(hooks);', '// checkBounds(hooks);\n'))), /checkBounds is called/);
  reports(conformanceCallProblems(header, cmake, file('tests/unit/a_test.cpp', `TEST_CASE("A") {}\nvoid f() { ${calls} }\n`)), /checkErrors is called/);
  clean(conformanceCallProblems(header, cmake, source(calls)));

  clean(conformanceCallProblems(read(`${PRESENTATION_TESTS}/${CHECKS_HEADER}`), read(`${PLUGIN}/tests/CMakeLists.txt`), presentationTests()));
});
