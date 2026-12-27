// Host source rules (Krate Demo Phase 5, T032; FR-088, FR-124, FR-125, PD2, PD10; SC-015 / SC-017 source halves, SC-029
// input injection). The rules and the planted copies are plan specs/krate-demo-phase5/plan.md §7.5, the
// host-source-rules.test.mjs row (binding). Run from the repo root, no network:
//   node --test apps/krate-demo/host/tests/host-source-rules.test.mjs
// Built-ins only (node:test, node:assert/strict, node:fs, node:os, node:path). Every rule scans
// apps/krate-demo/host/src with comments stripped (string and character literals kept). Each rule passes on the real
// tree; each planted copy (one per name, in a copy of host/src under os.tmpdir(), removed after) is exactly one hit
// over all the rules together, and the same text in the file the rule allows, or in a comment, is no hit.
// The controller / view rule matches the method name after -> or . whatever the receiver is (plan §7.5's wording), so a
// call of a PluginUiCalls / PluginComponentCalls wrapper method of the same name outside plugin_ui_calls.cpp is a hit too.

import { after, test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const HOST_ROOT = path.resolve(import.meta.dirname, '..');
const CPP_EXTENSIONS = new Set(['.h', '.hpp', '.cpp', '.cc', '.inl']);

// PD10: the synchronisation wrapper, the controller / view / component-state call wrapper, and FR-125's audio-loop TUs.
const SYNC_WRAPPER_FILES = new Set(['host_sync.h', 'host_sync.cpp']);
const UI_CALL_WRAPPER_FILE = 'plugin_ui_calls.cpp';
const AUDIO_LOOP_FILES = [
  'process_loop.cpp', 'schedule.cpp', 'mirror.cpp', 'fixed_param_changes.h', 'audio_ring.h', 'spsc_ring.h',
  'note_tracker.h', 'host_log.cpp', 'host_sync.cpp', 'controller_tracker.h',
];
// PD2: the core never names IPlatform; app_main.cpp (the exe's TU) receives the quit function from it.
const PLATFORM_FILE = 'app_main.cpp';
// specs/krate-demo-phase12 plan §3.3: only the bridge names the plugin side's host adapter.
const PRESENTATION_BRIDGE_FILES = new Set(['presentation_bridge.h', 'presentation_bridge.cpp']);

// FR-124's list. The std names match exactly (std::condition_variable never matches std::condition_variable_any); the
// Win32 SRW / condition-variable / wait names match as prefixes, since the functions are AcquireSRWLockExclusive /
// AcquireSRWLockShared, SleepConditionVariableCS / SleepConditionVariableSRW, and the *Ex forms of the two waits.
const STD_SYNC_NAMES = [
  'mutex', 'recursive_mutex', 'timed_mutex', 'shared_mutex', 'condition_variable', 'condition_variable_any',
  'lock_guard', 'unique_lock', 'scoped_lock', 'shared_lock', 'future', 'promise', 'latch', 'barrier',
  'counting_semaphore', 'binary_semaphore',
];
const SYNC_NAMES = [
  ...STD_SYNC_NAMES.map((n) => ({ name: `std::${n}`, re: new RegExp(`\\bstd\\s*::\\s*${n}\\b`) })),
  { name: 'EnterCriticalSection', re: /\bEnterCriticalSection\b/ },
  { name: 'AcquireSRWLock', re: /\bAcquireSRWLock\w*/ },
  { name: 'SleepConditionVariable', re: /\bSleepConditionVariable\w*/ },
  { name: 'WaitForSingleObject', re: /\bWaitForSingleObject\w*/ },
  { name: 'WaitForMultipleObjects', re: /\bWaitForMultipleObjects\w*/ },
];

// Plan §7.5: controller / view / component-state methods, called as ->name( or .name(, only in plugin_ui_calls.cpp.
const UI_CALL_NAMES = [
  'setParamNormalized', 'getParamNormalized', 'getParameterInfo', 'getParamStringByValue', 'getParameterCount',
  'setComponentState', 'setComponentHandler', 'setState', 'getState', 'createView', 'isPlatformTypeSupported',
  'attached', 'removed', 'onSize', 'getSize', 'onFocus', 'canResize', 'checkSizeConstraint', 'setFrame',
  'setContentScaleFactor', 'getMidiControllerAssignment', 'getUnitByBus',
];
const uiCallRe = (n) => new RegExp(`(?:\\b([A-Za-z_]\\w*)\\s*(?:\\(\\s*\\))?\\s*)?(?:->|\\.)\\s*${n}\\s*\\(`);

// Spec B-3 (2026-12-17): a call through the wrappers themselves (PluginUiCalls / PluginComponentCalls, plan §3.14 /
// §3.16, whose methods carry the interface names) is the sanctioned route, not a hit. A receiver counts as a wrapper
// when some host source declares that identifier (variable, member, parameter or accessor) with a wrapper type and none
// declares it with a raw controller / view / component type; an undeclared receiver is always a hit.
const WRAPPER_DECL_RE = /\b(?:PluginUiCalls|PluginComponentCalls)\s*>?\s*[&*]?\s*(?:const\s+)?([A-Za-z_]\w*)/g;
const RAW_DECL_RE = /\b(?:IEditController2?|IPlugView|IComponent|IPlugFrame|IConnectionPoint)\s*>?\s*[&*]?\s*(?:const\s+)?([A-Za-z_]\w*)/g;
function wrapperReceivers(texts) {
  const wrapped = new Set();
  const raw = new Set();
  for (const text of texts) {
    for (const m of text.matchAll(WRAPPER_DECL_RE)) wrapped.add(m[1]);
    for (const m of text.matchAll(RAW_DECL_RE)) raw.add(m[1]);
  }
  for (const name of raw) wrapped.delete(name);
  return wrapped;
}

// FR-088: the host never delivers a key or wheel event to a view; called nowhere, plugin_ui_calls.cpp included.
const KEY_NAMES = ['onKeyDown', 'onKeyUp', 'onWheel'];
const keyCallRe = (n) => new RegExp(`\\b${n}\\s*\\(`);

// FR-125: the malloc family in the audio-loop TUs (the allocation detector counts operator new only).
const MALLOC_NAMES = [
  'malloc', 'calloc', 'realloc', '_aligned_malloc', 'aligned_alloc', '_strdup', 'strdup', 'HeapAlloc', 'VirtualAlloc',
];

// FR-088 / SC-029: no input-injection call and no mouse or key message anywhere in host/src.
const INJECTION_NAMES = [
  { name: 'SendInput', re: /\bSendInput\b/ },
  { name: 'mouse_event', re: /\bmouse_event\b/ },
  { name: 'keybd_event', re: /\bkeybd_event\b/ },
  { name: 'WM_(L|R|M)BUTTON*', re: /\bWM_[LRM]BUTTON\w*/ },
  { name: 'WM_MOUSE*', re: /\bWM_MOUSE\w*/ },
  { name: 'WM_KEY*', re: /\bWM_KEY\w*/ },
  { name: 'WM_CHAR', re: /\bWM_CHAR\b/ },
];

// ---------------------------------------------------------------------------------------------------------------------
// File walking and comment stripping

function walk(dir, out = []) {
  if (!fs.existsSync(dir)) return out;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) walk(full, out);
    else if (entry.isFile() && CPP_EXTENSIONS.has(path.extname(entry.name))) out.push(full);
  }
  return out;
}

const rel = (root, file) => path.relative(root, file).split(path.sep).join('/');
const lineOf = (text, index) => text.slice(0, index).split('\n').length;

// Blanks // and /* */ comments with spaces (newlines kept, so indices and line numbers stay), leaving string, raw-string
// and character literals as they are. A ' after a digit or letter is a digit separator (1'000) or a literal prefix.
function stripCppComments(text) {
  let out = '';
  let i = 0;
  const n = text.length;
  const blank = (ch) => (ch === '\n' ? '\n' : ' ');
  while (i < n) {
    const c = text[i];
    const d = text[i + 1];
    if (c === '/' && d === '/') {
      while (i < n && text[i] !== '\n') { out += ' '; i++; }
      continue;
    }
    if (c === '/' && d === '*') {
      out += '  ';
      i += 2;
      while (i < n && !(text[i] === '*' && text[i + 1] === '/')) { out += blank(text[i]); i++; }
      if (i < n) { out += '  '; i += 2; }
      continue;
    }
    if (c === 'R' && d === '"' && /(?:^|[^\w])(?:u8|u|U|L)?$/.test(text.slice(Math.max(0, i - 3), i))) {
      const open = text.indexOf('(', i + 2);
      const close = open < 0 ? -1 : text.indexOf(`)${text.slice(i + 2, open)}"`, open);
      const end = close < 0 ? n : close + (open - i - 2) + 2;
      out += text.slice(i, end);
      i = end;
      continue;
    }
    if (c === '"' || (c === "'" && !/[0-9A-Za-z_]/.test(text[i - 1] ?? ''))) {
      let j = i + 1;
      while (j < n && text[j] !== c && text[j] !== '\n') j += text[j] === '\\' ? 2 : 1;
      out += text.slice(i, Math.min(j + 1, n));
      i = j + 1;
      continue;
    }
    out += c;
    i++;
  }
  return out;
}

function findAll(text, regex) {
  const re = new RegExp(regex.source, regex.flags.includes('g') ? regex.flags : `${regex.flags}g`);
  return [...text.matchAll(re)];
}

// ---------------------------------------------------------------------------------------------------------------------
// The rules. scanHostSources(root) applies every rule to root/src and returns the hits, one string per match
// ("src/<file>:<line>: <rule>: <name>"); the real tree must return none.

function scanHostSources(root) {
  const srcDir = path.join(root, 'src');
  const hits = [];
  const files = walk(srcDir).map((file) => ({ file, text: stripCppComments(fs.readFileSync(file, 'utf8')) }));
  const wrappers = wrapperReceivers(files.map((f) => f.text));
  for (const { file, text } of files) {
    const base = path.basename(file);
    const where = rel(root, file);
    const report = (rule, name, re, exempt = () => false) => {
      for (const m of findAll(text, re)) {
        if (!exempt(m)) hits.push(`${where}:${lineOf(text, m.index)}: ${rule}: ${name}`);
      }
    };
    if (!SYNC_WRAPPER_FILES.has(base)) {
      for (const { name, re } of SYNC_NAMES) report('FR-124 sync name outside host_sync.{h,cpp}', name, re);
    }
    if (base !== UI_CALL_WRAPPER_FILE) {
      for (const n of UI_CALL_NAMES) report(`FR-124 controller / view call outside ${UI_CALL_WRAPPER_FILE}`, n, uiCallRe(n), (m) => m[1] !== undefined && wrappers.has(m[1]));
    }
    for (const n of KEY_NAMES) report('FR-088 key / wheel event delivered to a view', n, keyCallRe(n));
    if (AUDIO_LOOP_FILES.includes(base)) {
      for (const n of MALLOC_NAMES) report('FR-125 malloc family in an audio-loop TU', n, new RegExp(`\\b${n}\\b`));
    }
    for (const { name, re } of INJECTION_NAMES) report('FR-088 input injection', name, re);
    if (base !== PLATFORM_FILE) report(`PD2 IPlatform outside ${PLATFORM_FILE}`, 'IPlatform', /\bIPlatform\b/);
    if (!PRESENTATION_BRIDGE_FILES.has(base)) report('phase 12 adapter boundary outside presentation_bridge.{h,cpp}', 'PresentationHostAdapter', /\bPresentationHostAdapter\b/);
  }
  return hits;
}

// ---------------------------------------------------------------------------------------------------------------------
// Planting: one copy of host/src under os.tmpdir() (made on first use, removed after the run); each plant appends one
// line to one file of the copy, scans the copy and restores that file, so every scan sees exactly one plant.

let plantRoot = null;
after(() => {
  if (plantRoot) fs.rmSync(plantRoot, { recursive: true, force: true });
});

function scanWithPlant(file, line) {
  if (!plantRoot) {
    plantRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-host-source-rules-'));
    fs.cpSync(path.join(HOST_ROOT, 'src'), path.join(plantRoot, 'src'), { recursive: true });
  }
  const target = path.join(plantRoot, 'src', file);
  assert.ok(fs.existsSync(target), `plant target src/${file} does not exist`);
  const original = fs.readFileSync(target, 'utf8');
  try {
    fs.writeFileSync(target, `${original}\n${line}\n`);
    return scanHostSources(plantRoot);
  } finally {
    fs.writeFileSync(target, original);
  }
}

function assertOneHit(file, line, rule, name) {
  const hits = scanWithPlant(file, line);
  assert.equal(hits.length, 1, `plant "${line}" in src/${file}: expected exactly one hit, got ${JSON.stringify(hits)}`);
  assert.ok(hits[0].startsWith(`src/${file}:`), `plant in src/${file} reported elsewhere: ${hits[0]}`);
  assert.ok(hits[0].includes(rule) && hits[0].endsWith(`: ${name}`), `plant "${line}": expected rule "${rule}" naming ${name}, got ${hits[0]}`);
}

function assertNoHit(file, line) {
  assert.deepEqual(scanWithPlant(file, line), [], `plant "${line}" in src/${file} must be no hit`);
}

// ---------------------------------------------------------------------------------------------------------------------
// The real tree

test('1: the host sources exist and name the wrapper, audio-loop and bridge files of PD10, PD2 and phase 12', () => {
  const files = walk(path.join(HOST_ROOT, 'src')).map((f) => path.basename(f));
  assert.ok(files.length >= 20, `expected the host sources under ${path.join(HOST_ROOT, 'src')}, found ${files.length}`);
  for (const name of [...SYNC_WRAPPER_FILES, UI_CALL_WRAPPER_FILE, PLATFORM_FILE, ...AUDIO_LOOP_FILES, ...PRESENTATION_BRIDGE_FILES]) {
    assert.ok(files.includes(name), `src/${name} is missing: a rename would let a rule pass vacuously`);
  }
});

test('2: every rule passes on apps/krate-demo/host/src', () => {
  assert.deepEqual(scanHostSources(HOST_ROOT), []);
});

// ---------------------------------------------------------------------------------------------------------------------
// Self-tests: each planted copy is exactly one hit

const SYNC_RULE = 'FR-124 sync name outside host_sync.{h,cpp}';
const SYNC_PLANTS = [
  ['std::mutex', 'static std::mutex seededMutex;'],
  ['std::recursive_mutex', 'static std::recursive_mutex seededMutex;'],
  ['std::timed_mutex', 'static std::timed_mutex seededMutex;'],
  ['std::shared_mutex', 'static std::shared_mutex seededMutex;'],
  ['std::condition_variable', 'static std::condition_variable seededCv;'],
  ['std::condition_variable_any', 'static std::condition_variable_any seededCv;'],
  ['std::lock_guard', 'static void seeded(sync::Mutex& m) { std::lock_guard<sync::Mutex> g(m); }'],
  ['std::unique_lock', 'static void seeded(sync::Mutex& m) { std::unique_lock<sync::Mutex> g(m); }'],
  ['std::scoped_lock', 'static void seeded(sync::Mutex& m) { std::scoped_lock g(m); }'],
  ['std::shared_lock', 'static void seeded(sync::Mutex& m) { std::shared_lock<sync::Mutex> g(m); }'],
  ['std::future', 'static std::future<int> seededFuture;'],
  ['std::promise', 'static std::promise<int> seededPromise;'],
  ['std::latch', 'static std::latch seededLatch{1};'],
  ['std::barrier', 'static std::barrier<> seededBarrier{1};'],
  ['std::counting_semaphore', 'static std::counting_semaphore<4> seededSemaphore{0};'],
  ['std::binary_semaphore', 'static std::binary_semaphore seededSemaphore{0};'],
  ['EnterCriticalSection', 'static void seeded(CRITICAL_SECTION* cs) { EnterCriticalSection(cs); }'],
  ['AcquireSRWLock', 'static void seeded(SRWLOCK* lock) { AcquireSRWLockExclusive(lock); }'],
  ['SleepConditionVariable', 'static void seeded(CONDITION_VARIABLE* cv, SRWLOCK* l) { SleepConditionVariableSRW(cv, l, INFINITE, 0); }'],
  ['WaitForSingleObject', 'static void seeded(HANDLE h) { WaitForSingleObject(h, INFINITE); }'],
  ['WaitForMultipleObjects', 'static void seeded(const HANDLE* h) { WaitForMultipleObjects(2, h, TRUE, INFINITE); }'],
];
const SYNC_PLANT_FILES = ['rpc_server.cpp', 'ui_dispatcher.cpp', 'writer_thread.cpp', 'process_loop.cpp', 'editor_window.cpp', 'spsc_ring.h'];

test('3: self-test, FR-124 synchronisation names (SC-015: a planted std::mutex outside the wrapper is a hit)', () => {
  assert.equal(SYNC_PLANTS.length, SYNC_NAMES.length, 'one plant per FR-124 name');
  SYNC_PLANTS.forEach(([name, line], i) => assertOneHit(SYNC_PLANT_FILES[i % SYNC_PLANT_FILES.length], line, SYNC_RULE, name));
  assertNoHit('host_sync.cpp', 'static std::mutex seededMutex;');
  assertNoHit('host_sync.h', 'static void seeded(HANDLE h) { WaitForSingleObject(h, INFINITE); }');
  assertNoHit('rpc_server.cpp', '// static std::mutex seededMutex;');
  assertNoHit('rpc_server.cpp', '/* std::condition_variable cv; WaitForSingleObject(h, INFINITE); */');
  // A // inside a string literal does not start a comment: the code after it is still scanned.
  assertOneHit('rpc_server.cpp', 'static const char* seededUrl = "http://localhost"; static std::mutex seededMutex;', SYNC_RULE, 'std::mutex');
});

const UI_RULE = `FR-124 controller / view call outside ${UI_CALL_WRAPPER_FILE}`;
const UI_PLANT_ARGS = {
  setParamNormalized: 'id, 0.5', getParamNormalized: 'id', getParameterInfo: '0, info', getParamStringByValue: 'id, 0.5, text',
  getParameterCount: '', setComponentState: 'stream', setComponentHandler: 'handler', setState: 'stream', getState: 'stream',
  createView: '"editor"', isPlatformTypeSupported: 'Steinberg::kPlatformTypeHWND', attached: 'hwnd, Steinberg::kPlatformTypeHWND',
  removed: '', onSize: '&rect', getSize: '&rect', onFocus: 'true', canResize: '', checkSizeConstraint: '&rect',
  setFrame: 'frame', setContentScaleFactor: '2.0f', getMidiControllerAssignment: '0, 0, 64, id',
  getUnitByBus: 'Steinberg::Vst::kEvent, Steinberg::Vst::kInput, 0, 0, unit',
};
const UI_PLANT_FILES = ['plugin_session.cpp', 'parameter_dump.cpp', 'editor_window.cpp', 'state_blob.cpp', 'host_methods.cpp'];

test('4: self-test, controller / view / component-state calls only in plugin_ui_calls.cpp', () => {
  // Plan §7.5's named plants.
  assertOneHit('state_blob.cpp', 'static void seeded(Steinberg::Vst::IEditController* controller, Steinberg::IBStream* stream) { controller->setState(stream); }', UI_RULE, 'setState');
  assertOneHit('plugin_session.cpp', 'static void seeded(Steinberg::Vst::IComponent* component, Steinberg::IBStream* stream) { component->getState(stream); }', UI_RULE, 'getState');
  assertOneHit('editor_window.cpp', 'static void seeded(Steinberg::IPlugView* view) { view->onFocus(true); }', UI_RULE, 'onFocus');
  assertOneHit('editor_window.cpp', 'static void seeded(Steinberg::IPlugView* view) { view->isPlatformTypeSupported(Steinberg::kPlatformTypeHWND); }', UI_RULE, 'isPlatformTypeSupported');
  // One per name, through a pointer and through a reference in turn.
  assert.deepEqual(Object.keys(UI_PLANT_ARGS), UI_CALL_NAMES, 'one plant per controller / view method name');
  UI_CALL_NAMES.forEach((name, i) => {
    const call = i % 2 === 0 ? `target->${name}(${UI_PLANT_ARGS[name]})` : `target.${name} (${UI_PLANT_ARGS[name]})`;
    assertOneHit(UI_PLANT_FILES[i % UI_PLANT_FILES.length], `static void seeded() { ${call}; }`, UI_RULE, name);
    assertNoHit(UI_CALL_WRAPPER_FILE, `static void seeded() { ${call}; }`);
  });
  assertNoHit('state_blob.cpp', '// controller->setState(stream);');
  // Spec B-3: through a wrapper receiver is no hit; a raw receiver, or a name also declared raw, still is.
  assertNoHit('host_methods.cpp', 'static void seeded(PluginUiCalls& seededUi) { seededUi.setParamNormalized(1, 0.5); }');
  assertNoHit('host_methods.cpp', 'static void seeded(PluginComponentCalls* seededCalls, Steinberg::IBStream* s) { seededCalls->getState(s); }');
  assertNoHit('host_methods.cpp', 'static PluginUiCalls& seededUiOf(); static void seeded() { seededUiOf().getParamNormalized(1); }');
  assertOneHit('host_methods.cpp', 'static void seeded(Steinberg::Vst::IEditController* seededRaw) { seededRaw->setParamNormalized(1, 0.5); }', UI_RULE, 'setParamNormalized');
  assertOneHit('host_methods.cpp', 'static void seededA(PluginUiCalls& seededBoth); static void seededB(Steinberg::Vst::IEditController* seededBoth) { seededBoth->getParamNormalized(1); }', UI_RULE, 'getParamNormalized');
});

const KEY_RULE = 'FR-088 key / wheel event delivered to a view';
const KEY_PLANT_ARGS = { onKeyDown: "'a', 0, 0", onKeyUp: "'a', 0, 0", onWheel: '1.0f' };

test('5: self-test, onKeyDown / onKeyUp / onWheel called nowhere, plugin_ui_calls.cpp included (FR-088)', () => {
  for (const file of [UI_CALL_WRAPPER_FILE, 'editor_window.cpp']) {
    for (const name of KEY_NAMES) {
      assertOneHit(file, `static void seeded(Steinberg::IPlugView* view) { view->${name}(${KEY_PLANT_ARGS[name]}); }`, KEY_RULE, name);
    }
  }
  assertNoHit('editor_window.cpp', '/* view->onKeyDown(key, 0, 0); view->onWheel(1.0f); */');
});

const MALLOC_RULE = 'FR-125 malloc family in an audio-loop TU';
const MALLOC_PLANTS = [
  ['malloc', 'static void* seeded() { return std::malloc(16); }'],
  ['calloc', 'static void* seeded() { return std::calloc(1, 16); }'],
  ['realloc', 'static void* seeded(void* p) { return std::realloc(p, 32); }'],
  ['_aligned_malloc', 'static void* seeded() { return _aligned_malloc(64, 16); }'],
  ['aligned_alloc', 'static void* seeded() { return std::aligned_alloc(16, 64); }'],
  ['_strdup', 'static char* seeded(const char* s) { return _strdup(s); }'],
  ['strdup', 'static char* seeded(const char* s) { return strdup(s); }'],
  ['HeapAlloc', 'static void* seeded() { return HeapAlloc(GetProcessHeap(), 0, 64); }'],
  ['VirtualAlloc', 'static void* seeded() { return VirtualAlloc(nullptr, 4096, MEM_COMMIT, PAGE_READWRITE); }'],
];

test('6: self-test, the malloc family in each audio-loop TU of PD10 (SC-017: a planted malloc is a hit)', () => {
  assert.deepEqual(MALLOC_PLANTS.map(([name]) => name), MALLOC_NAMES, 'one plant per malloc-family name');
  // Each audio-loop TU receives one plant; there are at least as many TUs as names, so every name is planted too.
  assert.ok(AUDIO_LOOP_FILES.length >= MALLOC_PLANTS.length, 'every malloc-family name is planted');
  AUDIO_LOOP_FILES.forEach((file, i) => {
    const [name, line] = MALLOC_PLANTS[i % MALLOC_PLANTS.length];
    assertOneHit(file, line, MALLOC_RULE, name);
  });
  // Outside the audio loop the rule does not apply.
  assertNoHit('rpc_server.cpp', 'static void* seeded() { return std::malloc(16); }');
  assertNoHit('process_loop.cpp', '// static void* seeded() { return std::malloc(16); }');
});

const INJECTION_RULE = 'FR-088 input injection';
const INJECTION_PLANTS = [
  ['SendInput', 'static void seeded(INPUT* in) { SendInput(1, in, sizeof(INPUT)); }'],
  ['mouse_event', 'static void seeded() { mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0); }'],
  ['keybd_event', 'static void seeded() { keybd_event(VK_SPACE, 0, 0, 0); }'],
  ['WM_(L|R|M)BUTTON*', 'static void seeded(HWND w) { PostMessageW(w, WM_LBUTTONDOWN, 0, 0); }'],
  ['WM_(L|R|M)BUTTON*', 'static void seeded(HWND w) { PostMessageW(w, WM_RBUTTONUP, 0, 0); }'],
  ['WM_(L|R|M)BUTTON*', 'static void seeded(HWND w) { SendMessageW(w, WM_MBUTTONDBLCLK, 0, 0); }'],
  ['WM_MOUSE*', 'static void seeded(HWND w) { SendMessageW(w, WM_MOUSEMOVE, 0, 0); }'],
  ['WM_MOUSE*', 'static void seeded(HWND w) { PostMessageW(w, WM_MOUSEWHEEL, 0, 0); }'],
  ['WM_KEY*', 'static void seeded(HWND w) { PostMessageW(w, WM_KEYDOWN, VK_SPACE, 0); }'],
  ['WM_KEY*', 'static void seeded(HWND w) { SendMessageW(w, WM_KEYUP, VK_SPACE, 0); }'],
  ['WM_CHAR', "static void seeded(HWND w) { PostMessageW(w, WM_CHAR, 'a', 0); }"],
];
const INJECTION_PLANT_FILES = ['editor_window.cpp', 'ui_dispatcher.cpp', 'app_main.cpp', UI_CALL_WRAPPER_FILE, 'host_app.cpp'];

test('7: self-test, no input-injection call or mouse / key message anywhere in host/src (FR-088, SC-029)', () => {
  assert.deepEqual([...new Set(INJECTION_PLANTS.map(([name]) => name))], INJECTION_NAMES.map(({ name }) => name), 'every injection name is planted');
  INJECTION_PLANTS.forEach(([name, line], i) => assertOneHit(INJECTION_PLANT_FILES[i % INJECTION_PLANT_FILES.length], line, INJECTION_RULE, name));
  assertNoHit('editor_window.cpp', '// SendInput(1, in, sizeof(INPUT)); PostMessageW(w, WM_KEYDOWN, VK_SPACE, 0);');
});

test('8: self-test, IPlatform only in app_main.cpp (PD2)', () => {
  const line = 'static void seeded() { Steinberg::Vst::EditorHost::IPlatform::instance().quit(); }';
  assertOneHit('host_app.cpp', line, `PD2 IPlatform outside ${PLATFORM_FILE}`, 'IPlatform');
  assertOneHit('editor_window.h', 'using SeededPlatform = Steinberg::Vst::EditorHost::IPlatform;', `PD2 IPlatform outside ${PLATFORM_FILE}`, 'IPlatform');
  assertNoHit(PLATFORM_FILE, line);
  assertNoHit('host_app.cpp', `// ${line}`);
});

test('9: self-test, PresentationHostAdapter only in presentation_bridge.{h,cpp} (specs/krate-demo-phase12 plan §3.3)', () => {
  const line = 'static void seeded(Krate::Plugins::Presentation::PresentationHostAdapter& adapter) { (void)adapter; }';
  assertOneHit('host_methods.cpp', line, 'phase 12 adapter boundary outside presentation_bridge.{h,cpp}', 'PresentationHostAdapter');
  for (const file of PRESENTATION_BRIDGE_FILES) assertNoHit(file, line);
  assertNoHit('host_methods.cpp', `// ${line}`);
  assertNoHit('host_methods.cpp', `/* ${line} */`);
});
