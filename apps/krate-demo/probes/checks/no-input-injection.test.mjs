// Tests for no-input-injection.mjs (specs/krate-demo-phase1 FR-014, SC-002, task T025).
// Every forbidden text below is built from fragments (tasks.md rule 5), so this file itself scans clean.
import { test, after } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { PATTERNS, ROOTS, ROOT_CASES, SELF_TEST_CASES, findHits, selfTest, scan } from './no-input-injection.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const SCRIPT = path.join(HERE, 'no-input-injection.mjs');
const REAL_REPO = path.resolve(HERE, '..', '..', '..', '..');
const PROBES = 'apps/krate-demo/probes';
const EVIDENCE = 'specs/krate-demo-phase1/evidence';
// The three roots Phase 3 adds (specs/krate-demo-phase3 plan §6 "Both Phase 1 checkers cover the new code").
const FIXTURE = 'apps/krate-demo/fixture-plugin';
const PRESENTATION = 'plugins/shared/src/presentation';
const EVIDENCE3 = 'specs/krate-demo-phase3/evidence';
// The roots of Phases 9, 10 and 12 (specs/krate-demo-phase12 FR-061, SC-022: the host's production source).
const ORCHESTRATOR = 'apps/krate-demo/src';
const CAPTURE_TESTS = 'apps/krate-demo/tests/capture-real';
const HOST_TESTS = 'apps/krate-demo/host/tests';
const EVIDENCE9 = 'specs/krate-demo-phase9/evidence';
const EVIDENCE10 = 'specs/krate-demo-phase10/evidence';
const HOST_SRC = 'apps/krate-demo/host/src';
const EVIDENCE12 = 'specs/krate-demo-phase12/evidence';
const ALL_ROOTS = [PROBES, EVIDENCE, FIXTURE, PRESENTATION, EVIDENCE3, ORCHESTRATOR, CAPTURE_TESTS, HOST_TESTS, EVIDENCE9,
  EVIDENCE10, HOST_SRC, EVIDENCE12];

const WIN32_CALLS = ['Send' + 'Input', 'mouse' + '_event', 'keybd' + '_event', 'SetCursor' + 'Pos'];
const MESSAGE_FNS = ['Post', 'Send', 'SendNotify']
  .flatMap((verb) => ['', 'A', 'W'].map((suffix) => `${verb}Mess` + `age${suffix}`));
const MESSAGE_FAMILIES = [
  { family: 'BUTTON', id: 'win32-message-button', message: 'WM_' + 'LBUTTON' + 'DOWN' },
  { family: 'BUTTON', id: 'win32-message-button', message: 'WM_' + 'XBUTTON' + 'UP' },
  { family: 'MOUSE', id: 'win32-message-mouse', message: 'WM_' + 'MOUSE' + 'MOVE' },
  { family: 'KEY', id: 'win32-message-key', message: 'WM_' + 'KEY' + 'DOWN' },
  { family: 'CHAR', id: 'win32-message-char', message: 'WM_' + 'CHAR' },
  { family: 'SYSKEY', id: 'win32-message-syskey', message: 'WM_' + 'SYSKEY' + 'UP' },
];
const VIEW_EVENTS = ['onMouse' + 'Down', 'onMouse' + 'Moved', 'onMouse' + 'Up', 'onKey' + 'Down', 'onKey' + 'Up'];
const NODE_PACKAGES = ['robot' + 'js', '@nut' + '-tree/nut-js', 'nut' + '-js', 'node-key' + '-sender', 'io' + 'hook',
  'node-window' + '-manager', 'ffi' + '-napi'];
const USER32 = 'user' + '32';
// VSTGUI's current event API (plan §6 "VSTGUI's current event API"): every name of the new member-call rule.
const EVENT_API = ['dispatch' + 'Event', 'dispatchEventTo' + 'Children', 'dispatchEventTo' + 'SubViews',
  'onMouseDown' + 'Event', 'onMouseUp' + 'Event', 'onMouseMove' + 'Event', 'onMouseWheel' + 'Event',
  'onKeyboard' + 'Event', 'onMouse' + 'Event'];
const [DISPATCH_EVENT, TO_CHILDREN, , MOUSE_DOWN_EVENT, , , , KEYBOARD_EVENT, MOUSE_EVENT] = EVENT_API;
const PLATFORM_ON_EVENT = 'platformOn' + 'Event';

// Each caught case is one fixture file whose forbidden text sits on line 2 (line 1 is a header line), under `dir`.
const CAUGHT = [];
const addCaught = (name, ext, line, id, dir = PROBES) => CAUGHT.push({ name, ext, text: `// fixture\n${line}\n`, id, dir });

for (const fn of WIN32_CALLS) addCaught(`win32 call ${fn}`, 'cpp', `UINT n = ::${fn}(1, &in, sizeof(in));`, 'win32-input-call');
for (const fn of MESSAGE_FNS) {
  for (const { message, id } of MESSAGE_FAMILIES) {
    addCaught(`${fn} with ${message}`, 'cpp', `${fn}(hwnd, ${message}, wParam, MAKELPARAM(10, 20));`, id);
  }
}
for (const ev of VIEW_EVENTS) {
  addCaught(`.${ev}( call`, 'cpp', `view.${ev}(where, buttons);`, 'vstgui-view-event-call');
  addCaught(`->${ev}( call`, 'cpp', `view->${ev}(where, buttons);`, 'vstgui-view-event-call');
}
const platformMouseDown = 'platformOn' + 'MouseDown';
addCaught(`${platformMouseDown}( call`, 'cpp', `frame->${platformMouseDown}(event);`, 'vstgui-platform-mouse-call');
for (const pkg of NODE_PACKAGES) {
  addCaught(`import of ${pkg}`, 'mjs', `import auto from '${pkg}';`, 'node-input-package');
  addCaught(`require of ${pkg}`, 'js', `const auto = require("${pkg}");`, 'node-input-package');
  addCaught(`dynamic import of ${pkg}`, 'mjs', `const auto = await import('${pkg}');`, 'node-input-package');
}
addCaught('user32 FFI', 'mjs', `const lib = ffi.Library('${USER32}', { GetCursorPos: ['bool', ['pointer']] });`,
  'node-user32-ffi');
addCaught('user32.dll FFI', 'js', `const lib = koffi.load("${USER32}.dll");`, 'node-user32-ffi');
for (const ev of EVENT_API) {
  addCaught(`.${ev}( call`, 'cpp', `view.${ev} (event);`, 'vstgui-event-dispatch-call');
  addCaught(`->${ev}( call`, 'cpp', `view->${ev} (event);`, 'vstgui-event-dispatch-call');
}
addCaught(`${PLATFORM_ON_EVENT}( call`, 'cpp', `frame->${PLATFORM_ON_EVENT}(event);`, 'vstgui-platform-event-call');
// The plan §6 cases, in the root each names.
addCaught('fixture: Escape through the modal view', 'cpp', `frame->getModalView ()->${KEYBOARD_EVENT} (e);`,
  'vstgui-event-dispatch-call', FIXTURE);
addCaught('presentation: frame dispatch', 'cpp', `frame->${DISPATCH_EVENT} (ev);`, 'vstgui-event-dispatch-call',
  PRESENTATION);
addCaught('view mouse-down event', 'cpp', `view.${MOUSE_DOWN_EVENT} (down);`, 'vstgui-event-dispatch-call');
addCaught('dispatch to children', 'cpp', `container->${TO_CHILDREN} (ev);`, 'vstgui-event-dispatch-call');
addCaught('frame mouse hook', 'cpp', `frame->${MOUSE_EVENT} (ev, frame);`, 'vstgui-event-dispatch-call');
addCaught('platform frame callback', 'cpp', `callback->${PLATFORM_ON_EVENT} (ev);`, 'vstgui-platform-event-call');
// Per new root, the plan §6 caught file.
addCaught('fixture: Win32 input call', 'cpp', `UINT n = ::${WIN32_CALLS[0]}(1, &in, sizeof(in));`, 'win32-input-call',
  FIXTURE);
addCaught(`presentation: ->${VIEW_EVENTS[0]}( call`, 'cpp', `owner->${VIEW_EVENTS[0]}(where, buttons);`,
  'vstgui-view-event-call', PRESENTATION);
addCaught('phase 3 evidence: user32 FFI string', 'mjs', `const lib = koffi.load('${USER32}');`, 'node-user32-ffi',
  EVIDENCE3);

// Per Phase 12 root, one caught file.
addCaught('host source: Win32 input call', 'cpp', `UINT n = ::${WIN32_CALLS[0]}(1, &in, sizeof(in));`, 'win32-input-call',
  HOST_SRC);
addCaught('phase 12 evidence: user32 FFI string', 'mjs', `const lib = koffi.load('${USER32}');`, 'node-user32-ffi',
  EVIDENCE12);

const fnPost = MESSAGE_FNS[0];
const callFn = WIN32_CALLS[0];
const CLEAN = [
  { name: 'PostMessage with WM_APP + 1', ext: 'cpp', text: `${fnPost}(hwnd, WM_APP + 1, 0, 0);\n` },
  { name: 'forbidden call inside a // comment', ext: 'cpp', text: `int a = 0; // ::${callFn}(1, &in, sizeof(in));\n` },
  { name: 'forbidden call inside a /* */ comment', ext: 'cpp', text: `/* ::${callFn}(1, &in,\n sizeof(in)); */ int b;\n` },
  { name: 'forbidden import inside a js // comment', ext: 'mjs', text: `// import auto from '${NODE_PACKAGES[0]}';\n` },
  { name: 'forbidden import inside a js /* */ comment', ext: 'mjs', text: `/* require('${NODE_PACKAGES[4]}') */\n` },
  // VSTGUI's current event API: a qualified base call and an override declaration (plan §6).
  { name: 'qualified base call of the mouse-down event', ext: 'cpp', dir: FIXTURE,
    text: `CViewContainer::${MOUSE_DOWN_EVENT} (event);\n` },
  { name: 'keyboard event override declaration', ext: 'h', dir: PRESENTATION,
    text: `void ${KEYBOARD_EVENT} (KeyboardEvent& event) override;\n` },
  // Per new root, the plan §6 clean file.
  { name: 'fixture: qualified legacy base call', ext: 'cpp', dir: FIXTURE,
    text: `CViewContainer::${VIEW_EVENTS[0]} (where, buttons);\n` },
  { name: 'presentation: legacy override declaration', ext: 'h', dir: PRESENTATION,
    text: `CMouseEventResult ${VIEW_EVENTS[0]} (CPoint& where, const CButtonState& buttons) override;\n` },
  { name: 'phase 3 evidence: import of the exempt window-rect module', ext: 'mjs', dir: EVIDENCE3,
    text: `import * as rect from '../../../${PROBES}/capture/window-rect.mjs';\n` },
  // Each new root reads only its own file kinds.
  { name: 'presentation root ignores .mjs', ext: 'mjs', dir: PRESENTATION, text: `const s = "${USER32}.dll";\n` },
  { name: 'fixture root ignores .uidesc', ext: 'uidesc', dir: FIXTURE, text: `::${callFn}(1, &in, sizeof(in));\n` },
  { name: 'phase 3 evidence root ignores .cpp', ext: 'cpp', dir: EVIDENCE3, text: `::${callFn}(1, &in, sizeof(in));\n` },
];

function writeFile(root, rel, text) {
  const full = path.join(root, ...rel.split('/'));
  fs.mkdirSync(path.dirname(full), { recursive: true });
  fs.writeFileSync(full, text);
}

function makeRepo(files) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-noinj-'));
  for (const dir of ALL_ROOTS) fs.mkdirSync(path.join(root, ...dir.split('/')), { recursive: true });
  for (const [rel, text] of Object.entries(files)) writeFile(root, rel, text);
  return root;
}

const tempRoots = [];
after(() => { for (const root of tempRoots) fs.rmSync(root, { recursive: true, force: true }); });
const tempRepo = (files) => { const root = makeRepo(files); tempRoots.push(root); return root; };

// One repo holds every caught and clean fixture; one scan covers them all.
const fixtureFiles = {};
CAUGHT.forEach((c, i) => { c.relPath = `${c.dir}/fx/caught-${String(i).padStart(3, '0')}.${c.ext}`; fixtureFiles[c.relPath] = c.text; });
CLEAN.forEach((c, i) => { c.relPath = `${c.dir ?? PROBES}/fx/clean-${i}.${c.ext}`; fixtureFiles[c.relPath] = c.text; });
const fixtureRepo = tempRepo(fixtureFiles);
const fixtureHits = scan({ repoRoot: fixtureRepo });
const hitsOf = (relPath) => fixtureHits.filter((h) => h.relPath === relPath);

for (const c of CAUGHT) {
  test(`caught: ${c.name}`, () => {
    assert.deepEqual(hitsOf(c.relPath), [{ relPath: c.relPath, line: 2, pattern: c.id }]);
  });
}

for (const c of CLEAN) {
  test(`clean: ${c.name}`, () => {
    assert.deepEqual(hitsOf(c.relPath), []);
  });
}

test('every pattern of the table has a caught fixture here and in the self-test', () => {
  const ids = PATTERNS.map((p) => p.id);
  assert.deepEqual([...new Set(CAUGHT.map((c) => c.id))].sort(), [...ids].sort());
  for (const id of ids) assert.ok(SELF_TEST_CASES.some((c) => c.expect === id), `self-test has no caught case for ${id}`);
});

test('ROOTS are the roots of Phases 1, 3, 9, 10 and 12, with their file kinds', () => {
  assert.deepEqual(ROOTS, [
    { root: PROBES, exts: ['.mjs', '.js', '.cjs', '.cpp', '.h', '.hpp', '.json', 'CMakeLists.txt'] },
    { root: EVIDENCE, exts: ['.js', '.mjs', '.json'] },
    { root: FIXTURE, exts: ['.cpp', '.h', '.mjs', 'CMakeLists.txt'] },
    { root: PRESENTATION, exts: ['.cpp', '.h'] },
    { root: EVIDENCE3, exts: ['.js', '.mjs', '.json'] },
    { root: ORCHESTRATOR, exts: ['.ts'] },
    { root: CAPTURE_TESTS, exts: ['.ts'], optional: true },
    { root: HOST_TESTS, exts: ['.cpp', '.h'] },
    { root: EVIDENCE9, exts: ['.js', '.mjs', '.json'] },
    { root: EVIDENCE10, exts: ['.js', '.mjs', '.json'] },
    { root: HOST_SRC, exts: ['.cpp', '.h'] },
    { root: EVIDENCE12, exts: ['.js', '.mjs', '.json'] },
  ]);
});

test('the self-test has a caught and a clean file in each Phase 3 and Phase 12 root', () => {
  for (const root of [FIXTURE, PRESENTATION, EVIDENCE3, HOST_SRC, EVIDENCE12]) {
    const own = ROOT_CASES.filter((c) => c.relPath.startsWith(`${root}/`));
    assert.ok(own.some((c) => c.expect !== null), `no caught root case in ${root}`);
    assert.ok(own.some((c) => c.expect === null), `no clean root case in ${root}`);
  }
});

test('Node package patterns apply to js files only', () => {
  assert.deepEqual(findHits(`const s = "${USER32}.dll";`, 'cpp'), []);
  assert.equal(findHits(`const s = "${USER32}.dll";`, 'js').length, 1);
});

test('exemption: window-rect.mjs may name user32, nowhere else may, and its input calls are still caught', () => {
  const exemptRel = `${PROBES}/capture/window-rect.mjs`;
  const otherRel = `${PROBES}/capture/other.mjs`;
  const user32Line = `const dll = "${USER32}.dll";\n`;
  const repoRoot = tempRepo({
    [exemptRel]: `${user32Line}${WIN32_CALLS[0]}(1, inputs, 40);\n`,
    [otherRel]: user32Line,
  });
  assert.deepEqual(scan({ repoRoot }), [
    { relPath: otherRel, line: 1, pattern: 'node-user32-ffi' },
    { relPath: exemptRel, line: 2, pattern: 'win32-input-call' },
  ]);
});

test('second root: a forbidden import in a lane script under the evidence folder is caught', () => {
  const rel = `${EVIDENCE}/lane-x.js`;
  const repoRoot = tempRepo({
    [rel]: `'use strict';\nconst auto = require('${NODE_PACKAGES[0]}');\n`,
    [`${EVIDENCE}/notes.md`]: `const auto = require('${NODE_PACKAGES[0]}');\n`,
  });
  assert.deepEqual(scan({ repoRoot }), [{ relPath: rel, line: 2, pattern: 'node-input-package' }]);
});

test('CLI prints one line per root, in the order of ROOTS', () => {
  const r = spawnSync(process.execPath, [SCRIPT, '--repo', tempRepo({})], { encoding: 'utf8' });
  assert.equal(r.status, 0, r.stdout + r.stderr);
  assert.deepEqual(r.stdout.split(/\r?\n/).filter((l) => l.startsWith('root: ')), ALL_ROOTS.map((root) => `root: ${root}`));
});

test('CLI prints relPath:line: pattern and exits 1 on a hit, exits 0 on a clean repo', () => {
  const dirty = tempRepo({ [`${PROBES}/a.cpp`]: `\n\n::${callFn}(1, &in, sizeof(in));\n` });
  const bad = spawnSync(process.execPath, [SCRIPT, '--repo', dirty], { encoding: 'utf8' });
  assert.equal(bad.status, 1);
  assert.ok(bad.stdout.split(/\r?\n/).includes(`${PROBES}/a.cpp:3: win32-input-call`), bad.stdout);

  const clean = tempRepo({ [`${PROBES}/b.cpp`]: `${fnPost}(hwnd, WM_APP + 1, 0, 0);\n` });
  const good = spawnSync(process.execPath, [SCRIPT, '--repo', clean], { encoding: 'utf8' });
  assert.equal(good.status, 0, good.stdout + good.stderr);
});

test('selfTest() over the pattern table reports no failure', () => {
  assert.deepEqual(selfTest(), []);
});

test('--self-test exits 0', () => {
  const r = spawnSync(process.execPath, [SCRIPT, '--self-test'], { encoding: 'utf8' });
  assert.equal(r.status, 0, r.stdout + r.stderr);
  assert.equal(r.stderr, '');
});

test('real tree scans clean', () => {
  assert.deepEqual(scan({ repoRoot: REAL_REPO }), []);
});
