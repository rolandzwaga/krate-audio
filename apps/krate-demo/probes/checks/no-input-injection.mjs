// No input injection under the probes and the Phase 1 lane scripts (specs/krate-demo-phase1 FR-014, SC-002; plan
// §3.8; task T025), and under the Phase 3 fixture, Presentation API and lane scripts (specs/krate-demo-phase3 plan §6,
// task T014), and under the Phase 9 orchestrator source, capture tests, host tests and lane scripts (specs/krate-demo-
// phase9 plan 3.15, task T018), and under the Phase 10 lane scripts and records (specs/krate-demo-phase10 FR-067,
// task T024), and under the host's production source and the Phase 12 lane scripts and records (specs/krate-demo-phase12
// FR-061, task T024). Usage: node no-input-injection.mjs [--self-test] [--repo <root>]
// Prints each root as `root: <path>`, each hit as `relPath:line: pattern`, and exits 1 on any hit. Node built-ins only.
// The pattern table and the self-test fixtures are written so they do not match themselves (tasks.md rule 5): names
// sit inside regex alternations, and fixture texts are joined from fragments.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { stripComments, scanFiles, walk } from './lib/scan.mjs';

// Roots and their scanned file names (plan §3.8): the whole probe tree, and the lane scripts and records of evidence/.
export const ROOTS = [
  { root: 'apps/krate-demo/probes', exts: ['.mjs', '.js', '.cjs', '.cpp', '.h', '.hpp', '.json', 'CMakeLists.txt'] },
  { root: 'specs/krate-demo-phase1/evidence', exts: ['.js', '.mjs', '.json'] },
  // Phase 3 (specs/krate-demo-phase3 plan §6 "Both Phase 1 checkers cover the new code"): the fixture plugin, the
  // Presentation API's shared code and the Phase 3 lane scripts and records.
  { root: 'apps/krate-demo/fixture-plugin', exts: ['.cpp', '.h', '.mjs', 'CMakeLists.txt'] },
  { root: 'plugins/shared/src/presentation', exts: ['.cpp', '.h'] },
  { root: 'specs/krate-demo-phase3/evidence', exts: ['.js', '.mjs', '.json'] },
  // Phase 9 (specs/krate-demo-phase9 plan 3.15, FR-063): the orchestrator source, the opt-in desktop capture tests,
  // the host test code and the Phase 9 lane scripts and records.
  { root: 'apps/krate-demo/src', exts: ['.ts'] },
  // `optional`: lib/scan.mjs's walk throws on a missing directory; this root may not exist yet, so it is skipped then.
  { root: 'apps/krate-demo/tests/capture-real', exts: ['.ts'], optional: true },
  { root: 'apps/krate-demo/host/tests', exts: ['.cpp', '.h'] },
  { root: 'specs/krate-demo-phase9/evidence', exts: ['.js', '.mjs', '.json'] },
  // Phase 10 (specs/krate-demo-phase10 FR-067, SC-014): the Phase 10 lane scripts and records.
  { root: 'specs/krate-demo-phase10/evidence', exts: ['.js', '.mjs', '.json'] },
  // Phase 12 (specs/krate-demo-phase12 FR-061, SC-022): the host's production source, and the Phase 12 lane scripts and
  // records.
  { root: 'apps/krate-demo/host/src', exts: ['.cpp', '.h'] },
  { root: 'specs/krate-demo-phase12/evidence', exts: ['.js', '.mjs', '.json'] },
];

const WIN32_MESSAGE_CALL = String.raw`\b(?:PostMessage[AW]?|SendMessage[AW]?|SendNotifyMessage[AW]?)\s*\([^;]*`;
const message = (family) => new RegExp(WIN32_MESSAGE_CALL + family, 'g');

// `langs` names the languages a pattern applies to (lib/scan.mjs language names); absent = every scanned file.
// The button family is `WM_\w*BUTTON\w*`, FR-014's `WM_*BUTTON*`, which also covers the non-client WM_NC*BUTTON* forms.
export const PATTERNS = [
  { id: 'win32-input-call', re: /\b(?:SendInput|mouse_event|keybd_event|SetCursorPos)\s*\(/g },
  { id: 'win32-message-button', re: message(String.raw`\bWM_\w*BUTTON\w*`) },
  { id: 'win32-message-mouse', re: message(String.raw`\bWM_MOUSE\w*`) },
  { id: 'win32-message-key', re: message(String.raw`\bWM_KEY\w*`) },
  { id: 'win32-message-char', re: message(String.raw`\bWM_CHAR\b`) },
  { id: 'win32-message-syskey', re: message(String.raw`\bWM_SYSKEY\w*`) },
  { id: 'vstgui-view-event-call', re: /(?:\.|->)\s*(?:onMouseDown|onMouseMoved|onMouseUp|onKeyDown|onKeyUp)\s*\(/g },
  { id: 'vstgui-platform-mouse-call', re: /\bplatformOnMouse\w*\s*\(/g },
  // VSTGUI's current event API (specs/krate-demo-phase3 plan §6): a member call of a dispatch entry point or an
  // event handler, and the platform frame callback. A qualified base call and an override definition stay clean.
  {
    id: 'vstgui-event-dispatch-call',
    re: /(?:\.|->)\s*(?:dispatchEvent|dispatchEventToChildren|dispatchEventToSubViews|onMouseDownEvent|onMouseUpEvent|onMouseMoveEvent|onMouseWheelEvent|onKeyboardEvent|onMouseEvent)\s*\(/g,
  },
  { id: 'vstgui-platform-event-call', re: /\bplatformOnEvent\s*\(/g },
  {
    id: 'node-input-package',
    langs: ['js'],
    re: /(?:\bfrom|\bimport\s*\(?|\brequire\s*\()\s*['"`](?:@nut-tree[^'"`/]*\/[^'"`]*|(?:robotjs|nut-js|node-key-sender|iohook|node-window-manager|ffi-napi)(?:\/[^'"`]*)?)['"`]/g,
  },
  { id: 'node-user32-ffi', langs: ['js'], re: /['"`]user32(?:\.dll)?['"`]/gi },
];

// One file, one pattern each (FR-014 "Ruling 2026-12-15"): every other pattern still scans the file.
export const EXEMPTIONS = [
  { relPath: 'apps/krate-demo/probes/capture/window-rect.mjs', pattern: 'node-user32-ffi' }, // read-only window queries
  { relPath: 'apps/krate-demo/src/capture/win32-query.ts', pattern: 'node-user32-ffi' }, // read-only window queries
];
const exempt = (relPath, pattern) => EXEMPTIONS.some((e) => e.relPath === relPath && e.pattern === pattern);

const langOf = (relPath) => (/\.(?:(?:m|c)?js|ts)$/i.test(relPath) ? 'js' : 'other');

// The files of one root as scanFiles returns them. lib/scan.mjs knows no comment syntax for `.ts` (langFor throws),
// so a `.ts` file is stripped with the js rules, which also cover TypeScript's comments, strings and regex literals.
function rootFiles(repoRoot, { root, exts, optional }) {
  const dir = path.resolve(repoRoot, root);
  if (optional && !fs.existsSync(dir)) return [];
  if (!exts.includes('.ts')) return scanFiles({ repoRoot, roots: [root], exts });
  return walk(dir, { exts }).map((file) => {
    const text = fs.readFileSync(file, 'utf8');
    return { relPath: path.relative(repoRoot, file).split(path.sep).join('/'), text, code: stripComments(text, 'js') };
  });
}

/** Hits in comment-stripped `code` of language `lang` ('js' or anything else), as [{ line, pattern }] in text order. */
export function findHits(code, lang) {
  const hits = [];
  for (const { id, re, langs } of PATTERNS) {
    if (langs && !langs.includes(lang)) continue;
    for (const m of code.matchAll(re)) {
      hits.push({ line: code.slice(0, m.index).split('\n').length, pattern: id, index: m.index });
    }
  }
  return hits.sort((a, b) => a.index - b.index).map(({ line, pattern }) => ({ line, pattern }));
}

/** Every hit under the ROOTS of `repoRoot`, as [{ relPath, line, pattern }] in root, file and text order. */
export function scan({ repoRoot }) {
  const hits = [];
  for (const entry of ROOTS) {
    for (const { relPath, code } of rootFiles(repoRoot, entry)) {
      for (const hit of findHits(code, langOf(relPath))) {
        if (!exempt(relPath, hit.pattern)) hits.push({ relPath, ...hit });
      }
    }
  }
  return hits;
}

// In-memory fixtures: one caught case per pattern (`expect` = its id), and the clean cases (`expect` = null).
const j = (...parts) => parts.join('');
const postMessage = j('Post', 'Message');
const sendInput = j('Send', 'Input');
export const SELF_TEST_CASES = [
  { lang: 'cpp', expect: 'win32-input-call', text: j('UINT n = ::', sendInput, '(1, &in, sizeof(in));') },
  { lang: 'cpp', expect: 'win32-input-call', text: j('::', 'SetCursor', 'Pos(10, 20);') },
  { lang: 'cpp', expect: 'win32-message-button', text: j(postMessage, '(hwnd, WM_', 'LBUTTON', 'DOWN, 0, 0);') },
  { lang: 'cpp', expect: 'win32-message-button', text: j('Send', 'MessageW(hwnd, WM_', 'NCRBUTTON', 'UP, 0, 0);') },
  { lang: 'cpp', expect: 'win32-message-mouse', text: j('SendNotify', 'MessageA(hwnd, WM_', 'MOUSE', 'WHEEL, 0, 0);') },
  { lang: 'cpp', expect: 'win32-message-key', text: j(postMessage, 'W(hwnd,\n  WM_', 'KEY', 'DOWN, VK_SPACE, 0);') },
  { lang: 'cpp', expect: 'win32-message-char', text: j(postMessage, '(hwnd, WM_', 'CHAR, L\'a\', 0);') },
  { lang: 'cpp', expect: 'win32-message-syskey', text: j(postMessage, '(hwnd, WM_', 'SYSKEY', 'DOWN, VK_MENU, 0);') },
  { lang: 'cpp', expect: 'vstgui-view-event-call', text: j('view.', 'onMouse', 'Down(where, buttons);') },
  { lang: 'cpp', expect: 'vstgui-view-event-call', text: j('view->', 'onKey', 'Up(event);') },
  { lang: 'cpp', expect: 'vstgui-platform-mouse-call', text: j('frame->', 'platformOn', 'MouseMoved(event);') },
  { lang: 'js', expect: 'node-input-package', text: j('import robot from \'', 'robot', 'js\';') },
  { lang: 'js', expect: 'node-input-package', text: j('const { mouse } = require("@nut', '-tree/nut-js");') },
  { lang: 'js', expect: 'node-input-package', text: j('const hook = await import(\'io', 'hook\');') },
  { lang: 'js', expect: 'node-user32-ffi', text: j('const lib = koffi.load(\'', 'user', '32.dll\');') },
  { lang: 'cpp', expect: null, text: j(postMessage, '(hwnd, WM_APP + 1, 0, 0);') },
  { lang: 'cpp', expect: null, text: j('int a = 0; // ::', sendInput, '(1, &in, sizeof(in));') },
  { lang: 'cpp', expect: null, text: j('/* ::', sendInput, '(1, &in,\n sizeof(in)); */ int b;') },
  { lang: 'js', expect: null, text: j('// import robot from \'', 'robot', 'js\';') },
  { lang: 'cpp', expect: null, text: j('const char* s = "', 'user', '32.dll";') },
  // VSTGUI's current event API (specs/krate-demo-phase3 plan §6): member calls caught, a qualified base call and an
  // override declaration clean.
  { lang: 'cpp', expect: 'vstgui-event-dispatch-call', text: j('frame->getModalView ()->', 'onKeyboard', 'Event (e);') },
  { lang: 'cpp', expect: 'vstgui-event-dispatch-call', text: j('frame->', 'dispatch', 'Event (ev);') },
  { lang: 'cpp', expect: 'vstgui-event-dispatch-call', text: j('view.', 'onMouseDown', 'Event (down);') },
  { lang: 'cpp', expect: 'vstgui-event-dispatch-call', text: j('container->', 'dispatchEventTo', 'Children (ev);') },
  { lang: 'cpp', expect: 'vstgui-event-dispatch-call', text: j('frame->', 'onMouse', 'Event (ev, frame);') },
  { lang: 'cpp', expect: 'vstgui-platform-event-call', text: j('callback->', 'platformOn', 'Event (ev);') },
  { lang: 'cpp', expect: null, text: j('CViewContainer::', 'onMouseDown', 'Event (event);') },
  { lang: 'cpp', expect: null, text: j('void ', 'onKeyboard', 'Event (KeyboardEvent& event) override;') },
];

// Per Phase 3 root, one caught and one clean file (specs/krate-demo-phase3 plan §6): scanned from a temporary repo,
// so a root missing from ROOTS fails its caught case.
export const ROOT_CASES = [
  { relPath: 'apps/krate-demo/fixture-plugin/src/caught.cpp', expect: 'win32-input-call',
    text: j('UINT n = ::', sendInput, '(1, &in, sizeof(in));') },
  { relPath: 'apps/krate-demo/fixture-plugin/src/clean.cpp', expect: null,
    text: j('CViewContainer::', 'onMouse', 'Down (where, buttons);') },
  { relPath: 'plugins/shared/src/presentation/caught.cpp', expect: 'vstgui-view-event-call',
    text: j('owner->', 'onMouse', 'Down (where, buttons);') },
  { relPath: 'plugins/shared/src/presentation/clean.h', expect: null,
    text: j('CMouseEventResult ', 'onMouse', 'Down (CPoint& where, const CButtonState& buttons) override;') },
  { relPath: 'specs/krate-demo-phase3/evidence/caught.mjs', expect: 'node-user32-ffi',
    text: j('const lib = koffi.load(\'', 'user', '32\');') },
  { relPath: 'specs/krate-demo-phase3/evidence/clean.mjs', expect: null,
    text: 'import * as rect from \'../../../apps/krate-demo/probes/capture/window-rect.mjs\';' },
  // Phase 9 roots (specs/krate-demo-phase9 plan 3.15, FR-063, SC-013): one caught case per new root, and a caught
  // input call inside the one file whose user32 binding is exempt (the exemption covers that one pattern only).
  { relPath: 'apps/krate-demo/src/capture/caught.ts', expect: 'node-input-package',
    text: j('import { mouse } from \'@nut', '-tree/nut-js\';') },
  { relPath: 'apps/krate-demo/tests/capture-real/caught.ts', expect: 'node-user32-ffi',
    text: j('const lib: unknown = koffi.load(\'', 'user', '32.dll\');') },
  { relPath: 'apps/krate-demo/host/tests/caught_test.cpp', expect: 'win32-message-button',
    text: j(postMessage, '(hwnd, WM_', 'LBUTTON', 'DOWN, 0, 0);') },
  { relPath: 'specs/krate-demo-phase9/evidence/caught.mjs', expect: 'win32-input-call',
    text: j('const n = ', sendInput, '(1, inputs, size);') },
  { relPath: 'apps/krate-demo/src/capture/win32-query.ts', expect: 'win32-input-call',
    text: j('const lib = koffi.load(\'', 'user', '32.dll\');\nconst n: number = ', sendInput, '(1, inputs, size);') },
  // Phase 10 root (specs/krate-demo-phase10 FR-067, SC-014): the Phase 10 lane scripts and records.
  { relPath: 'specs/krate-demo-phase10/evidence/caught.mjs', expect: 'win32-input-call',
    text: j('const n = ', sendInput, '(1, inputs, size);') },
  // Phase 12 roots (specs/krate-demo-phase12 FR-061, SC-022): the host's production source, and the lane scripts.
  { relPath: 'apps/krate-demo/host/src/caught.cpp', expect: 'win32-message-mouse',
    text: j(postMessage, '(hwnd, WM_', 'MOUSE', 'MOVE, 0, 0);') },
  { relPath: 'apps/krate-demo/host/src/clean.h', expect: null, text: j(postMessage, '(hwnd, WM_APP + 1, 0, 0);') },
  { relPath: 'specs/krate-demo-phase12/evidence/caught.mjs', expect: 'win32-input-call',
    text: j('const n = ', sendInput, '(1, inputs, size);') },
  { relPath: 'specs/krate-demo-phase12/evidence/clean.mjs', expect: null, text: 'import fs from \'node:fs\';' },
];

function selfTestRoots() {
  const repoRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-noinj-self-'));
  try {
    for (const { root } of ROOTS) fs.mkdirSync(path.join(repoRoot, ...root.split('/')), { recursive: true });
    for (const { relPath, text } of ROOT_CASES) {
      const full = path.join(repoRoot, ...relPath.split('/'));
      fs.mkdirSync(path.dirname(full), { recursive: true });
      fs.writeFileSync(full, `${text}\n`);
    }
    const hits = scan({ repoRoot });
    return ROOT_CASES.flatMap(({ relPath, expect }) => {
      const got = hits.filter((h) => h.relPath === relPath).map((h) => h.pattern);
      const want = expect === null ? [] : [expect];
      return got.join() === want.join() ? [] : [`root case ${relPath}: want [${want}] got [${got}]`];
    });
  } finally {
    fs.rmSync(repoRoot, { recursive: true, force: true });
  }
}

/** Runs SELF_TEST_CASES through the same table and ROOT_CASES through scan(); returns the failures (empty = pass). */
export function selfTest() {
  const failures = [];
  SELF_TEST_CASES.forEach(({ lang, expect, text }, i) => {
    const got = findHits(stripComments(text, lang), lang === 'js' ? 'js' : 'other').map((h) => h.pattern);
    const want = expect === null ? [] : [expect];
    if (got.join() !== want.join()) failures.push(`case ${i} (${lang}): want [${want}] got [${got}]`);
  });
  failures.push(...selfTestRoots());
  return failures;
}

function main(argv) {
  let repoRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..', '..');
  let runSelfTest = false;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--self-test') runSelfTest = true;
    else if (argv[i] === '--repo' && i + 1 < argv.length) repoRoot = path.resolve(argv[++i]);
    else {
      console.error(`usage: node no-input-injection.mjs [--self-test] [--repo <root>] (unknown argument: ${argv[i]})`);
      return 2;
    }
  }
  if (runSelfTest) {
    const failures = selfTest();
    for (const f of failures) console.log(`self-test FAIL ${f}`);
    const total = SELF_TEST_CASES.length + ROOT_CASES.length;
    console.log(`no-input-injection self-test: ${total - failures.length}/${total} ok`);
    return failures.length === 0 ? 0 : 1;
  }
  for (const { root } of ROOTS) console.log(`root: ${root}`);
  const hits = scan({ repoRoot });
  for (const h of hits) console.log(`${h.relPath}:${h.line}: ${h.pattern}`);
  console.log(`no-input-injection: ${hits.length} hit(s)`);
  return hits.length === 0 ? 0 : 1;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = main(process.argv.slice(2));
}
