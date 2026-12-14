// No input injection under the probes and the Phase 1 lane scripts (specs/krate-demo-phase1 FR-014, SC-002; plan
// §3.8; task T025). Usage: node no-input-injection.mjs [--self-test] [--repo <root>]
// Prints each hit as `relPath:line: pattern` and exits 1 on any hit. Node built-ins only.
// The pattern table and the self-test fixtures are written so they do not match themselves (tasks.md rule 5): names
// sit inside regex alternations, and fixture texts are joined from fragments.
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { stripComments, scanFiles } from './lib/scan.mjs';

// Roots and their scanned file names (plan §3.8): the whole probe tree, and the lane scripts and records of evidence/.
export const ROOTS = [
  { root: 'apps/krate-demo/probes', exts: ['.mjs', '.js', '.cjs', '.cpp', '.h', '.hpp', '.json', 'CMakeLists.txt'] },
  { root: 'specs/krate-demo-phase1/evidence', exts: ['.js', '.mjs', '.json'] },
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
];
const exempt = (relPath, pattern) => EXEMPTIONS.some((e) => e.relPath === relPath && e.pattern === pattern);

const langOf = (relPath) => (/\.(?:m|c)?js$/i.test(relPath) ? 'js' : 'other');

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

/** Every hit under both roots of `repoRoot`, as [{ relPath, line, pattern }] in root, file and text order. */
export function scan({ repoRoot }) {
  const hits = [];
  for (const { root, exts } of ROOTS) {
    for (const { relPath, code } of scanFiles({ repoRoot, roots: [root], exts })) {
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
];

/** Runs SELF_TEST_CASES through the same table; returns the failures as strings (empty = pass). */
export function selfTest() {
  const failures = [];
  SELF_TEST_CASES.forEach(({ lang, expect, text }, i) => {
    const got = findHits(stripComments(text, lang), lang === 'js' ? 'js' : 'other').map((h) => h.pattern);
    const want = expect === null ? [] : [expect];
    if (got.join() !== want.join()) failures.push(`case ${i} (${lang}): want [${want}] got [${got}]`);
  });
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
    console.log(`no-input-injection self-test: ${SELF_TEST_CASES.length - failures.length}/${SELF_TEST_CASES.length} ok`);
    return failures.length === 0 ? 0 : 1;
  }
  const hits = scan({ repoRoot });
  for (const h of hits) console.log(`${h.relPath}:${h.line}: ${h.pattern}`);
  console.log(`no-input-injection: ${hits.length} hit(s)`);
  return hits.length === 0 ? 0 : 1;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  process.exitCode = main(process.argv.slice(2));
}
