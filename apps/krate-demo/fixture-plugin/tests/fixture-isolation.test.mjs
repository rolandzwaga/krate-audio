// Fixture isolation rules (Krate Demo Phase 3, T072; FR-002, FR-003, FR-054 static half, FR-061 negative half, FR-103, FR-106,
// SC-004, SC-020 CMake grep, SC-022; plan specs/krate-demo-phase3/plan.md §7.3, its last paragraphs bind every rule and
// every self-check seed). Run, no network:
//   node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs
// Built-ins only (node:test, node:assert/strict, node:fs, node:os, node:path). Each rule runs on the real fixture tree
// (it must pass) and on a temporary copy with one seeded violation (it must fail); the copies live under os.tmpdir()
// and are removed after each check.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const FIXTURE_ROOT = path.resolve(import.meta.dirname, '..');
const CPP_EXTENSIONS = new Set(['.h', '.hpp', '.cpp', '.cc', '.inl']);
const CONTROLLER_FILES = new Set(['fixture_controller.h', 'fixture_controller.cpp']);
const PROBE_POPUP_FILES = new Set(['fixture_probe_popups.h', 'fixture_probe_popups.cpp']);
const PROBE_DEFINE = 'KRATE_DEMO_FIXTURE_PROBE_POPUPS';
const PROBE_CORE = 'krate_demo_fixture_probe_core';

// ---------------------------------------------------------------------------------------------------------------------
// File walking and comment stripping

function walk(dir, accept, out = []) {
  if (!fs.existsSync(dir)) return out;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) walk(full, accept, out);
    else if (entry.isFile() && accept(entry.name)) out.push(full);
  }
  return out;
}

const isCpp = (name) => CPP_EXTENSIONS.has(path.extname(name));
const isCmake = (name) => name === 'CMakeLists.txt' || name.endsWith('.cmake');
const cppFiles = (root, sub) => walk(path.join(root, sub), isCpp);
const cmakeFiles = (root) => walk(root, isCmake);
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

// Blanks CMake line comments (# outside a quoted argument) and bracket comments (#[[ ]], #[=[ ]=]); length kept.
function blankCmakeComments(text) {
  let out = '';
  let i = 0;
  let inQuote = false;
  const n = text.length;
  while (i < n) {
    const c = text[i];
    if (inQuote) {
      out += c;
      if (c === '\\') { out += text[i + 1] ?? ''; i += 2; continue; }
      if (c === '"') inQuote = false;
      i++;
      continue;
    }
    if (c === '"') { inQuote = true; out += c; i++; continue; }
    if (c === '#') {
      const bracket = /^#\[(=*)\[/.exec(text.slice(i, i + 64));
      let end;
      if (bracket) {
        const close = text.indexOf(`]${bracket[1]}]`, i + bracket[0].length);
        end = close < 0 ? n : close + bracket[1].length + 2;
      } else {
        end = text.indexOf('\n', i);
        if (end < 0) end = n;
      }
      out += text.slice(i, end).replace(/[^\n]/g, ' ');
      i = end;
      continue;
    }
    out += c;
    i++;
  }
  return out;
}

const readStripped = (file) => stripCppComments(fs.readFileSync(file, 'utf8'));

function findAll(text, regex) {
  const re = new RegExp(regex.source, regex.flags.includes('g') ? regex.flags : `${regex.flags}g`);
  return [...text.matchAll(re)];
}

// ---------------------------------------------------------------------------------------------------------------------
// The rules. Each returns a list of violation strings ("file:line: what"); an empty list passes.

// FR-003 / FR-054 (static half): the processor's includes, resolved transitively through fixture src/, name no
// presentation/ path, no krate_presentation_vst3, no <mutex> and no <shared_mutex>. Returns the visited files too.
function processorIncludeCheck(root) {
  const srcDir = path.join(root, 'src');
  const starts = cppFiles(root, 'src').filter((f) => /^fixture_processor\./.test(path.basename(f)));
  const visited = new Set();
  const queue = [...starts];
  const violations = [];
  while (queue.length > 0) {
    const file = queue.shift();
    if (visited.has(file)) continue;
    visited.add(file);
    const text = readStripped(file);
    for (const m of findAll(text, /^[ \t]*#[ \t]*include[ \t]*([<"])([^>"\n]+)[>"]/m)) {
      const [, delim, target] = m;
      const where = `${rel(root, file)}:${lineOf(text, m.index)}`;
      if (/(?:^|\/)presentation\//.test(target)) violations.push(`${where}: includes a presentation/ path (${target})`);
      if (target.includes('krate_presentation_vst3')) violations.push(`${where}: includes krate_presentation_vst3 (${target})`);
      if (target === 'mutex' || target === 'shared_mutex') violations.push(`${where}: includes <${target}>`);
      if (delim !== '"') continue;
      for (const candidate of [path.join(path.dirname(file), target), path.join(srcDir, target)]) {
        const resolved = path.resolve(candidate);
        if (resolved.startsWith(path.resolve(srcDir) + path.sep) && fs.existsSync(resolved)) {
          queue.push(resolved);
          break;
        }
      }
    }
  }
  return { violations, visited: [...visited].map((f) => rel(root, f)).sort() };
}

// FR-106: the (b) IMessage candidate is gone; no fixture source in src/ uses IMessage or IConnectionPoint.
function messageViolations(root) {
  const violations = [];
  for (const file of cppFiles(root, 'src')) {
    const text = readStripped(file);
    for (const m of findAll(text, /\b(IMessage|IConnectionPoint)\b/)) {
      violations.push(`${rel(root, file)}:${lineOf(text, m.index)}: uses ${m[1]}`);
    }
  }
  return violations;
}

// FR-002: no CMake file under the fixture installs anything or adds a post-build step.
const CMAKE_FORBIDDEN = [
  { label: 'krate_plugin_install_', re: /krate_plugin_install_/i },
  { label: 'install(', re: /\binstall\s*\(/i },
  { label: 'POST_BUILD', re: /\bPOST_BUILD\b/i },
  { label: 'add_custom_command', re: /\badd_custom_command\b/i },
];

function cmakeForbiddenViolations(root) {
  const violations = [];
  for (const file of cmakeFiles(root)) {
    const text = fs.readFileSync(file, 'utf8');
    for (const { label, re } of CMAKE_FORBIDDEN) {
      for (const m of findAll(text, re)) violations.push(`${rel(root, file)}:${lineOf(text, m.index)}: ${label}`);
    }
  }
  return violations;
}

// Every class / struct with a base clause: { name, bases, index }. enum class is skipped.
function classBaseClauses(text) {
  const out = [];
  const re = /\b(?:class|struct)\s+(?:alignas\s*\([^)]*\)\s*)?(?:\[\[[^\]]*\]\]\s*)?(\w+)(?:\s+final)?\s*:(?!:)([^{;]*)\{/g;
  for (const m of text.matchAll(re)) {
    if (/\benum\s+$/.test(text.slice(Math.max(0, m.index - 16), m.index))) continue;
    out.push({ name: m[1], bases: m[2], index: m.index });
  }
  return out;
}

// FR-106 (c), rule 1: no class or struct in src/ other than FixtureController lists an I*Transport base.
function transportBaseCheck(root) {
  const violations = [];
  const controllerBases = [];
  for (const file of cppFiles(root, 'src')) {
    const text = readStripped(file);
    for (const { name, bases, index } of classBaseClauses(text)) {
      const transport = /\bI\w*Transport\b/.exec(bases);
      if (name === 'FixtureController') {
        controllerBases.push(bases.replace(/\s+/g, ' ').trim());
        continue;
      }
      if (transport) violations.push(`${rel(root, file)}:${lineOf(text, index)}: ${name} lists ${transport[0]} as a base`);
    }
  }
  return { violations, controllerBases };
}

// FR-106 (c), rule 2: DEF_INTERFACE(I*Transport) only in fixture_controller.{h,cpp}.
function defInterfaceViolations(root) {
  const violations = [];
  const files = [...cppFiles(root, 'src'), ...cppFiles(root, 'tests')];
  for (const file of files) {
    if (path.dirname(file) === path.join(root, 'src') && CONTROLLER_FILES.has(path.basename(file))) continue;
    const text = readStripped(file);
    for (const m of findAll(text, /\bDEF_INTERFACE\s*\(\s*(?:\w+::)*(I\w*Transport)\s*\)/)) {
      violations.push(`${rel(root, file)}:${lineOf(text, m.index)}: DEF_INTERFACE(${m[1]})`);
    }
  }
  return violations;
}

// FR-106 (c), rule 3: I*Transport::iid in src/ only in fixture_controller.{h,cpp}; and in src/ or tests/ no
// queryInterface for a transport IID on a view- or editor-named receiver.
const VIEW_QUERY_RE = /\b\w*(?:[Vv]iew|[Ee]ditor)\w*\s*(?:->|\.)\s*queryInterface\s*\([^)]*Transport::iid/;

function transportIidViolations(root) {
  const violations = [];
  for (const file of cppFiles(root, 'src')) {
    if (CONTROLLER_FILES.has(path.basename(file))) continue;
    const text = readStripped(file);
    for (const m of findAll(text, /\b(I\w*Transport)::iid\b/)) {
      violations.push(`${rel(root, file)}:${lineOf(text, m.index)}: ${m[1]}::iid outside the controller`);
    }
  }
  for (const file of [...cppFiles(root, 'src'), ...cppFiles(root, 'tests')]) {
    const text = readStripped(file);
    for (const m of findAll(text, VIEW_QUERY_RE)) {
      violations.push(`${rel(root, file)}:${lineOf(text, m.index)}: transport queried on a view (${m[0].split('(')[0].trim()})`);
    }
  }
  return violations;
}

// FR-061 (negative half): COptionMenu in src/ only in fixture_probe_popups.{h,cpp}.
function optionMenuViolations(root) {
  const violations = [];
  for (const file of cppFiles(root, 'src')) {
    if (PROBE_POPUP_FILES.has(path.basename(file))) continue;
    const text = readStripped(file);
    for (const m of findAll(text, /\bCOptionMenu\b/)) violations.push(`${rel(root, file)}:${lineOf(text, m.index)}: COptionMenu`);
  }
  return violations;
}

// SC-020: every KRATE_DEMO_FIXTURE_PROBE_POPUPS in the fixture's CMake files sits inside a
// target_compile_definitions( call whose first argument is krate_demo_fixture_probe_core. Any other occurrence
// (another call, another target, a comment) fails. Returns the occurrence count too.
function probeDefineCheck(root) {
  const violations = [];
  let occurrences = 0;
  for (const file of cmakeFiles(root)) {
    const raw = fs.readFileSync(file, 'utf8');
    const code = blankCmakeComments(raw);
    for (const m of findAll(raw, new RegExp(`\\b${PROBE_DEFINE}\\b`))) {
      occurrences++;
      const where = `${rel(root, file)}:${lineOf(raw, m.index)}`;
      let depth = 0;
      let open = -1;
      for (let i = m.index - 1; i >= 0; i--) {
        if (code[i] === ')') depth++;
        else if (code[i] === '(') {
          if (depth === 0) { open = i; break; }
          depth--;
        }
      }
      if (code.slice(m.index, m.index + m[0].length) !== m[0] || open < 0) {
        violations.push(`${where}: ${PROBE_DEFINE} outside any CMake command call`);
        continue;
      }
      const command = (/(\w+)\s*$/.exec(code.slice(0, open)) ?? [])[1] ?? '';
      const firstArg = (/^\s*([^\s)]+)/.exec(code.slice(open + 1)) ?? [])[1] ?? '';
      if (command.toLowerCase() !== 'target_compile_definitions' || firstArg !== PROBE_CORE) {
        violations.push(`${where}: ${PROBE_DEFINE} in ${command}(${firstArg} ...), only target_compile_definitions(${PROBE_CORE} ...) may carry it`);
      }
    }
  }
  return { violations, occurrences };
}

// FR-103: the gated KrateDemoFixture bundle and krate_demo_fixture_tests hold no probe element and no probe code
// path. In src/ and tests/ (fixture_probe_popups.{h,cpp} aside: only the probe core compiles them, rule 8), every
// probe identifier or probe.* id sits in a preprocessor region that exists only with KRATE_DEMO_FIXTURE_PROBE_POPUPS
// (#ifdef, #if defined(...), or the #else of #ifndef); the standard bundle's resources/editor.uidesc names no probe.*
// view, and resources/probe/editor.uidesc (the probe bundle's) is that file plus exactly the two probe views.
const PROBE_CODE_RE = /\bprobe\.\w|\b\w*Probe(?:Native|Generic|Popup)\w*|\bprobe(?:Native|Generic)\w*|\bplatformTooltipShown_\b/;
const STANDARD_UIDESC = 'resources/editor.uidesc';
const PROBE_UIDESC = 'resources/probe/editor.uidesc';
const PROBE_VIEW_IDS = ['probe.native_popup', 'probe.generic_popup'];

function probeRegionKind(directive) {
  const m = /^[ \t]*#[ \t]*(ifdef|ifndef|if|elif|else|endif)\b(.*)$/.exec(directive);
  if (!m) return null;
  const [, word, rest] = m;
  const names = new RegExp(`\\b${PROBE_DEFINE}\\b`).test(rest);
  if (word === 'ifdef') return { op: 'push', kind: names ? 'pos' : 'other' };
  if (word === 'ifndef') return { op: 'push', kind: names ? 'neg' : 'other' };
  if (word === 'if') {
    if (!names) return { op: 'push', kind: 'other' };
    const negated = new RegExp(`!\\s*(?:defined\\s*\\(?\\s*)?${PROBE_DEFINE}\\b`).test(rest);
    const compound = /&&|\|\|/.test(rest);
    return { op: 'push', kind: compound ? 'other' : negated ? 'neg' : 'pos' };
  }
  return { op: word };
}

function probeCodeViolations(root) {
  const violations = [];
  for (const file of [...cppFiles(root, 'src'), ...cppFiles(root, 'tests')]) {
    if (path.dirname(file) === path.join(root, 'src') && PROBE_POPUP_FILES.has(path.basename(file))) continue;
    const lines = readStripped(file).split(/\r?\n/);
    const stack = [];
    lines.forEach((line, index) => {
      const directive = probeRegionKind(line);
      if (directive) {
        if (directive.op === 'push') stack.push(directive.kind);
        else if (directive.op === 'endif') stack.pop();
        else if (stack.length > 0) {
          const top = stack.length - 1;
          stack[top] = directive.op === 'else' ? ({ pos: 'neg', neg: 'pos' }[stack[top]] ?? 'other') : 'other';
        }
      }
      if (stack.includes('pos')) return;
      const m = PROBE_CODE_RE.exec(line);
      if (m) violations.push(`${rel(root, file)}:${index + 1}: probe code outside a ${PROBE_DEFINE} region (${m[0]})`);
    });
  }
  return violations;
}

const uidescViews = (text) => text.replace(/<!--[\s\S]*?-->/g, '').split(/\r?\n/).map((l) => l.trim()).filter(Boolean);

function probeUidescViolations(root) {
  const violations = [];
  const standardFile = path.join(root, ...STANDARD_UIDESC.split('/'));
  const probeFile = path.join(root, ...PROBE_UIDESC.split('/'));
  const standard = uidescViews(fs.readFileSync(standardFile, 'utf8'));
  standard.forEach((line) => {
    if (/probe\./.test(line)) violations.push(`${STANDARD_UIDESC}: names a probe view (${line})`);
  });
  if (!fs.existsSync(probeFile)) {
    violations.push(`${PROBE_UIDESC}: missing (the probe bundle's editor)`);
    return violations;
  }
  const probe = uidescViews(fs.readFileSync(probeFile, 'utf8'));
  for (const id of PROBE_VIEW_IDS) {
    if (probe.filter((line) => line.includes(`custom-view-name="${id}"`)).length !== 1) violations.push(`${PROBE_UIDESC}: ${id} must appear exactly once`);
  }
  const probeWithout = probe.filter((line) => !PROBE_VIEW_IDS.some((id) => line.includes(`custom-view-name="${id}"`)));
  if (JSON.stringify(probeWithout) !== JSON.stringify(standard)) {
    violations.push(`${PROBE_UIDESC}: differs from ${STANDARD_UIDESC} by more than the two probe views`);
  }
  return violations;
}

// ---------------------------------------------------------------------------------------------------------------------
// Seeding: a temporary copy of the fixture tree with one edit applied.

function withSeed(edits, check) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-fixture-isolation-'));
  try {
    fs.cpSync(FIXTURE_ROOT, tmp, { recursive: true });
    for (const { file, append, replace } of edits) {
      const target = path.join(tmp, ...file.split('/'));
      let text = fs.readFileSync(target, 'utf8');
      if (replace) {
        assert.ok(text.includes(replace[0]), `seed anchor not found in ${file}: ${replace[0]}`);
        text = text.replace(replace[0], replace[1]);
      }
      if (append) text += `\n${append}\n`;
      fs.writeFileSync(target, text);
    }
    return check(tmp);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
}

function assertSeedFails(edits, rule, expected) {
  const violations = withSeed(edits, rule);
  assert.ok(violations.length > 0, `seed ${JSON.stringify(edits)} was not caught`);
  assert.ok(violations.some((v) => v.includes(expected)), `expected a violation naming "${expected}", got ${JSON.stringify(violations)}`);
}

function assertSeedPasses(edits, rule) {
  assert.deepEqual(withSeed(edits, rule), [], `seed ${JSON.stringify(edits)} must pass`);
}

const processorRule = (root) => processorIncludeCheck(root).violations;
const transportBaseRule = (root) => transportBaseCheck(root).violations;
const probeDefineRule = (root) => probeDefineCheck(root).violations;

// ---------------------------------------------------------------------------------------------------------------------
// The real tree

test('1: the processor includes, transitively through src/, no presentation path, transport library or mutex header', () => {
  const { violations, visited } = processorIncludeCheck(FIXTURE_ROOT);
  assert.deepEqual(violations, []);
  assert.ok(visited.includes('src/fixture_processor.cpp') && visited.includes('src/fixture_processor.h'), `processor sources not found: ${visited}`);
  assert.ok(visited.includes('src/fixture_ids.h'), `the include walk did not follow fixture_processor.cpp's quoted includes: ${visited}`);
});

test('2: no fixture source in src/ uses IMessage or IConnectionPoint', () => {
  assert.deepEqual(messageViolations(FIXTURE_ROOT), []);
});

test('3: no fixture CMake file installs or adds a post-build step', () => {
  assert.ok(cmakeFiles(FIXTURE_ROOT).length >= 2, 'the fixture CMake files were not found');
  assert.deepEqual(cmakeForbiddenViolations(FIXTURE_ROOT), []);
});

test('4: only FixtureController lists a transport base, and the real declaration passes', () => {
  const { violations, controllerBases } = transportBaseCheck(FIXTURE_ROOT);
  assert.deepEqual(violations, []);
  assert.equal(controllerBases.length, 1, `expected one FixtureController declaration, found ${controllerBases.length}`);
  assert.match(controllerBases[0], /\bIPresentationTransport\b/, 'the real FixtureController must list IPresentationTransport');
});

test('5: DEF_INTERFACE of a transport only in fixture_controller.{h,cpp}', () => {
  assert.deepEqual(defInterfaceViolations(FIXTURE_ROOT), []);
});

test('6: transport IIDs only in the controller, never queried on a view or editor', () => {
  assert.deepEqual(transportIidViolations(FIXTURE_ROOT), []);
});

test('7: COptionMenu in src/ only in fixture_probe_popups.{h,cpp}', () => {
  assert.deepEqual(optionMenuViolations(FIXTURE_ROOT), []);
});

test('8: KRATE_DEMO_FIXTURE_PROBE_POPUPS only in target_compile_definitions(krate_demo_fixture_probe_core ...)', () => {
  const { violations, occurrences } = probeDefineCheck(FIXTURE_ROOT);
  assert.deepEqual(violations, []);
  assert.ok(occurrences >= 1, 'the real CMake file must define the probe popups on the probe core');
});

// ---------------------------------------------------------------------------------------------------------------------
// Self-checks: each rule fails on its seeded violation

test('9: self-check, processor include rule', () => {
  assertSeedFails([{ file: 'src/fixture_processor.h', append: '#include <mutex>' }], processorRule, '<mutex>');
  assertSeedFails([{ file: 'src/fixture_processor.cpp', append: '#include <shared_mutex>' }], processorRule, '<shared_mutex>');
  assertSeedFails([{ file: 'src/fixture_processor.cpp', append: '#include "presentation/presentation_contract.h"' }], processorRule, 'presentation/ path');
  assertSeedFails([{ file: 'src/fixture_processor.cpp', append: '#include "krate_presentation_vst3/presentation_transport.h"' }], processorRule, 'krate_presentation_vst3');
  // Transitive: fixture_ids.h (reached from fixture_processor.cpp) pulls in fixture_test_seams.h, which includes <mutex>.
  assertSeedFails([{ file: 'src/fixture_ids.h', append: '#include "fixture_test_seams.h"' }], processorRule, '<mutex>');
  assertSeedPasses([{ file: 'src/fixture_processor.h', append: '// #include <mutex>' }], processorRule);
});

test('10: self-check, IMessage / IConnectionPoint rule', () => {
  assertSeedFails([{ file: 'src/fixture_controller.cpp', append: 'static Steinberg::Vst::IMessage* seededMessage = nullptr;' }], messageViolations, 'IMessage');
  assertSeedFails([{ file: 'src/fixture_editor.h', append: 'using SeededPoint = Steinberg::Vst::IConnectionPoint;' }], messageViolations, 'IConnectionPoint');
});

test('11: self-check, CMake install and post-build rule', () => {
  const seeds = [
    ['CMakeLists.txt', 'krate_plugin_install_presets(KrateDemoFixture)', 'krate_plugin_install_'],
    ['CMakeLists.txt', 'install(TARGETS KrateDemoFixture)', 'install('],
    ['tests/CMakeLists.txt', 'set(_seeded_step POST_BUILD)', 'POST_BUILD'],
    ['tests/CMakeLists.txt', 'add_custom_command(OUTPUT seeded.txt COMMAND echo)', 'add_custom_command'],
  ];
  for (const [file, append, expected] of seeds) assertSeedFails([{ file, append }], cmakeForbiddenViolations, expected);
});

test('12: self-check, plug-view transport rules (plan §7.3 seeds)', () => {
  assertSeedFails(
    [{
      file: 'src/fixture_editor.h',
      replace: ['class FixtureEditor : public Krate::Plugins::KrateVST3Editor {',
        'class FixtureEditor : public Krate::Plugins::KrateVST3Editor, public IPresentationTransport {'],
    }],
    transportBaseRule, 'FixtureEditor lists IPresentationTransport');
  assertSeedFails([{ file: 'src/fixture_editor.cpp', append: 'DEF_INTERFACE(IPresentationTransport)' }],
    defInterfaceViolations, 'DEF_INTERFACE(IPresentationTransport)');
  assertSeedFails([{ file: 'src/fixture_editor.cpp', append: 'static const auto seededIid = IPresentationTransport::iid;' }],
    transportIidViolations, 'IPresentationTransport::iid outside the controller');
  assertSeedFails(
    [{ file: 'tests/fixture_transport_test.cpp',
      append: 'static void seeded(Steinberg::IPlugView* plugView) { void* p = nullptr; plugView->queryInterface(IPresentationTransport::iid, &p); }' }],
    transportIidViolations, 'transport queried on a view');
});

test('13: self-check, COptionMenu rule', () => {
  const line = 'auto* m = new VSTGUI::COptionMenu (r, nullptr, -1);';
  assertSeedFails([{ file: 'src/fixture_overlays.cpp', append: line }], optionMenuViolations, 'COptionMenu');
  assertSeedPasses([{ file: 'src/fixture_probe_popups.cpp', append: line }], optionMenuViolations);
  assertSeedPasses([{ file: 'src/fixture_overlays.cpp', append: `// ${line}` }], optionMenuViolations);
});

test('14: self-check, probe define rule', () => {
  assertSeedFails([{ file: 'CMakeLists.txt', append: `target_compile_definitions(krate_demo_fixture_core PRIVATE ${PROBE_DEFINE})` }],
    probeDefineRule, 'krate_demo_fixture_core');
  assertSeedFails([{ file: 'CMakeLists.txt', append: `target_compile_definitions(KrateDemoFixture PRIVATE ${PROBE_DEFINE})` }],
    probeDefineRule, 'KrateDemoFixture');
});

test('15: no probe code path in the gated bundle or its tests (FR-103)', () => {
  assert.deepEqual(probeCodeViolations(FIXTURE_ROOT), []);
});

test('16: the standard editor.uidesc names no probe view; the probe bundle\'s adds exactly the two (FR-103)', () => {
  assert.deepEqual(probeUidescViolations(FIXTURE_ROOT), []);
});

test('17: self-check, probe code and uidesc rules', () => {
  const line = 'constexpr std::string_view kSeededProbe = "probe.native_popup";';
  assertSeedFails([{ file: 'src/fixture_provider.cpp', append: line }], probeCodeViolations, 'fixture_provider.cpp');
  assertSeedFails([{ file: 'tests/fixture_test_support.cpp', append: 'static bool seeded(const Krate::DemoFixture::FixtureViewState& v) { return v.probeNativePopupOpen; }' }],
    probeCodeViolations, 'probeNativePopupOpen');
  assertSeedFails([{ file: 'src/fixture_view_host.h', append: `#ifndef ${PROBE_DEFINE}\nbool seededOpenProbePopup();\n#endif` }],
    probeCodeViolations, 'seededOpenProbePopup');
  assertSeedFails([{ file: 'src/fixture_controller.h', append: `#ifdef ${PROBE_DEFINE}\n#else\nbool platformTooltipShown_ = false;\n#endif` }],
    probeCodeViolations, 'platformTooltipShown_');
  assertSeedPasses([{ file: 'src/fixture_provider.cpp', append: `#ifdef ${PROBE_DEFINE}\n${line}\n#endif` }], probeCodeViolations);
  assertSeedPasses([{ file: 'src/fixture_provider.cpp', append: `#if defined(${PROBE_DEFINE})\n${line}\n#endif` }], probeCodeViolations);
  assertSeedPasses([{ file: 'src/fixture_provider.cpp', append: `#ifndef ${PROBE_DEFINE}\n#else\n${line}\n#endif` }], probeCodeViolations);
  assertSeedPasses([{ file: 'src/fixture_provider.cpp', append: `// ${line}` }], probeCodeViolations);
  // The shared conformance probe's file name is no probe.* id (specs/krate-demo-phase17).
  assertSeedPasses([{ file: 'tests/fixture_test_support.cpp', append: '#include "presentation_conformance_probe.h"' }], probeCodeViolations);
  const probeView = '<view class="CView" custom-view-name="probe.native_popup" origin="20, 120" size="160, 24"/>';
  assertSeedFails([{ file: STANDARD_UIDESC, replace: ['</template>', `  ${probeView}\n  </template>`] }],
    probeUidescViolations, STANDARD_UIDESC);
  assertSeedFails([{ file: PROBE_UIDESC, replace: ['</template>', '  <view class="CView" custom-view-name="seeded.extra" origin="0, 0" size="1, 1"/>\n  </template>'] }],
    probeUidescViolations, 'more than the two probe views');
  assertSeedPasses([{ file: STANDARD_UIDESC, append: `<!-- ${probeView} -->` }], probeUidescViolations);
});
