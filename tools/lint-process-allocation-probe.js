#!/usr/bin/env node
//
// lint-process-allocation-probe.js
// =============================================================================
// Every plugin proves its Processor::process() allocates nothing on the audio
// thread, with the shared runtime probe
// (tests/test_helpers/process_allocation_probe.h,
// Krate::TestSupport::checkProcessAllocatesNothing). This lint requires, for every
// directory under plugins/ (plugins/shared excepted):
//   - a .cpp under the plugin's tests/ that calls checkProcessAllocatesNothing(
//     in code (not in a comment or a string), and
//   - that file registered in a CMakeLists.txt of the plugin (the plugin's own or
//     one under its tests/), outside a # comment; an unregistered test never runs.
// A new plugin fails until its test exists: the probe ships from the scaffold on,
// like checkPresetStatePaths (tools/lint-plugin-state-paths.js, check "probe"),
// whose shape this follows.
//
// Usage: node tools/lint-process-allocation-probe.js [--self-test]
// Exit codes: 0 = clean, 1 = violations, 2 = internal error.
// =============================================================================
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');

const PROBE_CALL = /\bcheckProcessAllocatesNothing\s*\(/;

function read(file) {
  return fs.readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
}

function filesUnder(dir, exts) {
  if (!fs.existsSync(dir)) return [];
  const out = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) out.push(...filesUnder(full, exts));
    else if (exts.includes(path.extname(entry.name))) out.push(full);
  }
  return out.sort();
}

/// The text with comments and string / char literal contents blanked (newlines kept).
function codeOnly(text) {
  const out = [];
  const n = text.length;
  const blank = (ch) => (ch === '\n' ? '\n' : ' ');
  let i = 0;
  while (i < n) {
    const c = text[i];
    const d = text[i + 1];
    if (c === '/' && d === '/') {
      while (i < n && text[i] !== '\n') out.push(' '), i++;
    } else if (c === '/' && d === '*') {
      out.push(' ', ' ');
      i += 2;
      while (i < n && !(text[i] === '*' && text[i + 1] === '/')) out.push(blank(text[i])), i++;
      if (i < n) out.push(' ', ' '), (i += 2);
    } else if (c === 'R' && d === '"' && !/\w/.test(text[i - 1] || '')) {
      const open = text.indexOf('(', i + 2);
      const delim = open === -1 ? '' : text.slice(i + 2, open);
      const end = open === -1 ? -1 : text.indexOf(`)${delim}"`, open);
      const stop = end === -1 ? n : end + delim.length + 2;
      out.push('R', '"');
      for (let k = i + 2; k < stop - 1; k++) out.push(blank(text[k]));
      if (stop - 1 > i + 1) out.push('"');
      i = stop;
    } else if (c === "'" && /[0-9A-Fa-f]/.test(text[i - 1] || '') && /[0-9A-Fa-f]/.test(d || '')) {
      out.push(c);  // a digit separator (1'000), not a char literal
      i++;
    } else if (c === '"' || c === "'") {
      out.push(c);
      i++;
      while (i < n && text[i] !== c && text[i] !== '\n') {
        if (text[i] === '\\' && i + 1 < n) out.push(' '), i++;
        out.push(blank(text[i]));
        i++;
      }
      if (i < n && text[i] === c) out.push(c), i++;
    } else {
      out.push(c);
      i++;
    }
  }
  return out.join('');
}

/// CMake text without its # comments (a commented-out source registers nothing).
function codeOnlyCmake(text) {
  return text.split('\n').map((line) => line.replace(/#.*$/, '')).join('\n');
}

function escapeRe(text) {
  return text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

function rel(root, file) {
  return path.relative(root, file).replace(/\\/g, '/');
}

function pluginsOf(root) {
  const dir = path.join(root, 'plugins');
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir, { withFileTypes: true })
    .filter((e) => e.isDirectory() && e.name !== 'shared')
    .map((e) => e.name)
    .sort();
}

/// Problems of one plugin: [] or one message.
function checkPlugin(root, plugin) {
  const dir = path.join(root, 'plugins', plugin);
  const probeFiles = filesUnder(path.join(dir, 'tests'), ['.cpp']).filter((f) => PROBE_CALL.test(codeOnly(read(f))));
  if (probeFiles.length === 0) {
    return [`plugins/${plugin}: no test calls Krate::TestSupport::checkProcessAllocatesNothing ` +
      '(tests/test_helpers/process_allocation_probe.h): its process() is never checked for audio-thread allocations'];
  }
  const cmakeFiles = [path.join(dir, 'CMakeLists.txt'),
    ...filesUnder(path.join(dir, 'tests'), ['.txt']).filter((f) => path.basename(f) === 'CMakeLists.txt')]
    .filter((f) => fs.existsSync(f));
  const cmakeText = cmakeFiles.map((f) => codeOnlyCmake(read(f))).join('\n');
  const registered = probeFiles.filter((f) =>
    new RegExp(`(^|[\\s/"(])${escapeRe(path.basename(f))}([\\s")]|$)`, 'm').test(cmakeText));
  if (registered.length === 0) {
    return [`plugins/${plugin}: ${probeFiles.map((f) => rel(root, f)).join(', ')} calls checkProcessAllocatesNothing ` +
      'but no CMakeLists.txt of the plugin registers it, so it never runs'];
  }
  return [];
}

function lint(root) {
  const plugins = pluginsOf(root);
  const problems = plugins.flatMap((p) => checkPlugin(root, p));
  return { plugins, problems };
}

function selfTest() {
  const probeTest = '#include "test_helpers/process_allocation_probe.h"\n' +
    'TEST_CASE("Zp_ProcessAllocatesNothing", "[zp]") {\n' +
    '    Krate::TestSupport::checkProcessAllocatesNothing(hooks);\n}\n';
  const cmakeOk = 'add_executable(zp_tests\n    unit/process_allocation_test.cpp   # the probe\n)\n';
  const cases = [
    ['a registered probe test passes', {}, 0, null],
    ['no plugin test calls the probe', { test: 'TEST_CASE("x") { somethingElse(hooks); }\n' }, 1, 'no test calls'],
    ['a probe call in a comment does not count',
      { test: '// Krate::TestSupport::checkProcessAllocatesNothing(hooks);\nTEST_CASE("x") {}\n' }, 1, 'no test calls'],
    ['a probe call in a string does not count',
      { test: 'const char* s = "checkProcessAllocatesNothing(hooks)";\n' }, 1, 'no test calls'],
    ['the probe test is not registered',
      { cmake: 'add_executable(zp_tests\n    unit/other_test.cpp\n)\n' }, 1, 'never runs'],
    ['a commented-out registration does not count',
      { cmake: 'add_executable(zp_tests\n    # unit/process_allocation_test.cpp\n)\n' }, 1, 'never runs'],
    ['a registration in the plugin CMakeLists counts',
      { cmake: null, pluginCmake: 'target_sources(zp_tests PRIVATE tests/unit/process_allocation_test.cpp)\n' }, 0, null],
    ['a file name that only shares a suffix does not register it',
      { cmake: 'add_executable(zp_tests\n    unit/my_process_allocation_test.cpp\n)\n' }, 1, 'never runs'],
    ['plugins/shared is not a plugin', { sharedOnly: true }, 0, null],
  ];
  let failed = 0;
  for (const [name, o, wantProblems, wantText] of cases) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-process-alloc-'));
    try {
      const write = (relPath, text) => {
        const file = path.join(root, relPath);
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, text);
      };
      if (o.sharedOnly) {
        write('plugins/shared/tests/test_x.cpp', 'TEST_CASE("x") {}\n');
      } else {
        write('plugins/zp/tests/unit/process_allocation_test.cpp', o.test ?? probeTest);
        if (o.cmake !== null) write('plugins/zp/tests/CMakeLists.txt', o.cmake ?? cmakeOk);
        if (o.pluginCmake) write('plugins/zp/CMakeLists.txt', o.pluginCmake);
      }
      const { problems } = lint(root);
      const ok = problems.length === wantProblems && (!wantText || problems.some((p) => p.includes(wantText)));
      if (!ok) {
        ++failed;
        console.log(`self-test FAIL: ${name}: want ${wantProblems} problem(s)${wantText ? ` naming "${wantText}"` : ''}, ` +
          `got ${problems.length}${problems.length ? `:\n  ${problems.join('\n  ')}` : ''}`);
      }
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  }
  console.log(failed ? `lint-process-allocation-probe --self-test: ${failed} of ${cases.length} FAILED`
    : `lint-process-allocation-probe --self-test: OK - ${cases.length} cases`);
  return failed ? 1 : 0;
}

function main() {
  if (process.argv.includes('--self-test')) return selfTest();
  const root = path.resolve(__dirname, '..');
  const { plugins, problems } = lint(root);
  if (problems.length > 0) {
    for (const p of problems) console.log(`::error::${p}`);
    console.log(`lint-process-allocation-probe: FAILED - ${problems.length} of ${plugins.length} plugins. Every plugin ` +
      'calls Krate::TestSupport::checkProcessAllocatesNothing from a registered test ' +
      '(tests/test_helpers/process_allocation_probe.h).');
    return 1;
  }
  console.log(`lint-process-allocation-probe: OK - ${plugins.length} plugins`);
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(`lint-process-allocation-probe: internal error: ${err.stack || err}`);
  process.exitCode = 2;
}
