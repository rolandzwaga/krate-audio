#!/usr/bin/env node
//
// lint-plugin-presentation.js
// =============================================================================
// Every plugin implements the Presentation API and proves it with the shared
// conformance probe, Krate::TestSupport::checkPresentationConformance
// (specs/krate-demo-phase17/spec.md, FR-040 to FR-042). For every directory under
// plugins/ (plugins/shared excepted) this lint requires:
//   - a .cpp under the plugin's tests/ that calls checkPresentationConformance(
//     in code (not in a comment or a string), and
//   - that file registered in a CMakeLists.txt of the plugin (the plugin's own or
//     one under its tests/), outside a comment; an unregistered test never runs.
// The call sits in a file that only a build with the Presentation API compiles. The
// lint reads text, so it sees the call in every tree.
//
// tools/lint-plugin-presentation-baseline.json lists the plugins that do not have
// the API yet. It only shrinks: it can hold nothing but the seven plugins it
// started with (ALLOWED), so a new plugin has the call from its first push.
//
// Rules:
//   no-call                  an unlisted plugin has no test that calls the probe
//   call-not-registered      it has one, but no CMakeLists.txt registers it
//   stale-entry              a listed plugin has the call: take it off the list
//   entry-without-directory  a listed name has no directory under plugins/
//   entry-not-allowed        a listed name is not one of the seven
//   bad-list                 the list is not { "plugins": [<distinct names>] }
//
// Usage: node tools/lint-plugin-presentation.js [--self-test | --root <dir>]
//   --root <dir>  check another tree, with that tree's own list
// Exit codes: 0 = clean, 1 = violations, 2 = internal or usage error.
// =============================================================================
'use strict';

const fs = require('fs');
const os = require('os');
const path = require('path');

const PROBE_CALL = /\bcheckPresentationConformance\s*\(/;
const LIST_FILE = 'tools/lint-plugin-presentation-baseline.json';
// Never add a name here: the list may only shrink.
const ALLOWED = Object.freeze(['disrumpo', 'gradus', 'innexus', 'iterum', 'membrum', 'ruinae', 'vorago']);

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

/// CMake text without its comments, # and #[[ ]] (a commented-out source registers nothing).
function codeOnlyCmake(text) {
  return text.replace(/#\[(=*)\[[\s\S]*?\]\1\]|#.*/g, '');
}

function escapeRe(text) {
  return text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

function rel(root, file) {
  return path.relative(root, file).replace(/\\/g, '/');
}

function pluginsOf(root) {
  return fs.readdirSync(path.join(root, 'plugins'), { withFileTypes: true })
    .filter((e) => e.isDirectory() && e.name !== 'shared')
    .map((e) => e.name)
    .sort();
}

/// The listed names, or null when the file is missing, no JSON or of another shape.
function readList(root) {
  let doc;
  try {
    doc = JSON.parse(read(path.join(root, LIST_FILE)));
  } catch {
    return null;
  }
  const ok = doc !== null && typeof doc === 'object' && Object.keys(doc).join() === 'plugins' &&
    Array.isArray(doc.plugins) && doc.plugins.every((p) => typeof p === 'string' && p !== '') &&
    new Set(doc.plugins).size === doc.plugins.length;
  return ok ? doc.plugins : null;
}

/// The .cpp files under the plugin's tests/ that call the probe in code.
function callersOf(root, plugin) {
  return filesUnder(path.join(root, 'plugins', plugin, 'tests'), ['.cpp'])
    .filter((f) => PROBE_CALL.test(codeOnly(read(f))));
}

function isRegistered(root, plugin, file) {
  const dir = path.join(root, 'plugins', plugin);
  const cmakeFiles = [path.join(dir, 'CMakeLists.txt'),
    ...filesUnder(path.join(dir, 'tests'), ['.txt']).filter((f) => path.basename(f) === 'CMakeLists.txt')]
    .filter((f) => fs.existsSync(f));
  const name = new RegExp(`(^|[\\s/"(])${escapeRe(path.basename(file))}([\\s")]|$)`, 'm');
  return cmakeFiles.some((f) => name.test(codeOnlyCmake(read(f))));
}

/// Problems of a tree, `listed` as readList returns it: [{ plugin, rule, text }].
function checkTree(root, listed) {
  if (listed === null) {
    return [{ plugin: null, rule: 'bad-list',
      text: `${LIST_FILE} is missing or is not { "plugins": [<distinct plugin names>] }` }];
  }
  const problems = [];
  const plugins = pluginsOf(root);
  for (const plugin of listed) {
    if (!ALLOWED.includes(plugin)) {
      problems.push({ plugin, rule: 'entry-not-allowed',
        text: `${LIST_FILE} lists ${plugin}; it can only hold ${ALLOWED.join(', ')}. Give the plugin the probe call instead` });
    } else if (!plugins.includes(plugin)) {
      problems.push({ plugin, rule: 'entry-without-directory',
        text: `${LIST_FILE} lists ${plugin}, but plugins/${plugin} does not exist: remove the entry` });
    }
  }
  for (const plugin of plugins) {
    const callers = callersOf(root, plugin);
    const files = callers.map((f) => rel(root, f)).join(', ');
    if (ALLOWED.includes(plugin) && listed.includes(plugin)) {
      if (callers.length > 0) {
        problems.push({ plugin, rule: 'stale-entry',
          text: `${files} calls checkPresentationConformance: remove ${plugin} from ${LIST_FILE}` });
      }
    } else if (callers.length === 0) {
      problems.push({ plugin, rule: 'no-call',
        text: `plugins/${plugin}: no test calls Krate::TestSupport::checkPresentationConformance: ` +
          'its Presentation API is never checked against the contract' });
    } else if (!callers.some((f) => isRegistered(root, plugin, f))) {
      problems.push({ plugin, rule: 'call-not-registered',
        text: `${files} calls checkPresentationConformance, but no CMakeLists.txt of plugins/${plugin} ` +
          'registers it, so it never runs' });
    }
  }
  return problems;
}

/// One run over a tree: { code, problems, lines }.
function run(root) {
  const plugins = pluginsOf(root);
  const listed = readList(root);
  const problems = checkTree(root, listed);
  if (problems.length > 0) {
    return { code: 1, problems, lines: [
      ...problems.map((p) => `::error::${p.rule}: ${p.text}`),
      `lint-plugin-presentation: FAILED (${problems.length} problem(s), ${plugins.length} plugins)`] };
  }
  return { code: 0, problems, lines: [
    `lint-plugin-presentation: OK (${plugins.length} plugins, ${listed.length} listed)`] };
}

function selfTest() {
  const TEST = 'tests/unit/presentation/presentation_conformance_test.cpp';
  const TEST_NAME = path.basename(TEST);
  const call = '#include "test_helpers/presentation_conformance_probe.h"\n' +
    'TEST_CASE("Zp_PresentationConformance", "[zp]") {\n' +
    '    Krate::TestSupport::checkPresentationConformance(hooks);\n}\n';
  const noCall = 'TEST_CASE("Zp_Other", "[zp]") {}\n';
  const withCall = {
    [TEST]: call,
    'tests/CMakeLists.txt': `target_sources(zp_tests PRIVATE\n    unit/presentation/${TEST_NAME}   # the probe\n)\n`,
  };
  const zpTest = (text) => ({ zp: { ...withCall, [TEST]: text } });
  const zpCmake = (text) => ({ zp: { ...withCall, 'tests/CMakeLists.txt': text } });
  const list = (names) => JSON.stringify({ plugins: names });
  const without = (name) => ALLOWED.filter((p) => p !== name);

  // Each case starts from a clean tree: the seven listed plugins without a call, plugins/shared without
  // one, and "zp" with a registered call. `zp` replaces zp's files, `add` adds plugins (or replaces their
  // files), `drop` leaves plugin directories out, `list` is the text of the list file (null = no file).
  const cases = [
    ['a registered call passes; shared and the listed plugins are not asked', {}, []],

    ['the call removed', zpTest(noCall), ['zp:no-call']],
    ['the call only in a line comment', zpTest(`// checkPresentationConformance(hooks);\n${noCall}`), ['zp:no-call']],
    ['the call only in a block comment',
      zpTest(`/* a\ncheckPresentationConformance(hooks);\n*/\n${noCall}`), ['zp:no-call']],
    ['the call only in a string',
      zpTest('const char* s = "checkPresentationConformance(hooks)";\n'), ['zp:no-call']],
    ['the call only in a raw string',
      zpTest('const char* s = R"x("checkPresentationConformance(hooks))x";\n'), ['zp:no-call']],
    ['the call after a comment and a string counts', zpTest(`/* "a */ const char* s = "// b";\n${call}`), []],
    ['a longer function name is not the call',
      zpTest('void f() { recheckPresentationConformance(h); }\n'), ['zp:no-call']],
    ['a call outside tests/ does not count',
      { zp: { 'src/x.cpp': call, 'CMakeLists.txt': 'target_sources(zp PRIVATE src/x.cpp)\n' } }, ['zp:no-call']],

    ['no CMakeLists.txt registers the test file',
      zpCmake('target_sources(zp_tests PRIVATE unit/other_test.cpp)\n'), ['zp:call-not-registered']],
    ['the plugin has no CMakeLists.txt', { zp: { [TEST]: call } }, ['zp:call-not-registered']],
    ['registered only in a # comment',
      zpCmake(`target_sources(zp_tests PRIVATE\n    # unit/presentation/${TEST_NAME}\n)\n`), ['zp:call-not-registered']],
    ['registered only in a bracket comment',
      zpCmake(`#[[\nunit/presentation/${TEST_NAME}\n]]\n`), ['zp:call-not-registered']],
    ['a file name that only shares a suffix does not register it',
      zpCmake(`target_sources(zp_tests PRIVATE unit/my_${TEST_NAME})\n`), ['zp:call-not-registered']],
    ['a registration in the plugin\'s own CMakeLists.txt counts',
      { zp: { [TEST]: call, 'CMakeLists.txt': `target_sources(zp_tests PRIVATE ${TEST})\n` } }, []],

    ['a listed plugin has the call', { add: { vorago: withCall } }, ['vorago:stale-entry']],
    ['a listed plugin has the call, not registered', { add: { vorago: { [TEST]: call } } }, ['vorago:stale-entry']],
    ['a listed plugin has the call only in a comment',
      { add: { vorago: { ...withCall, [TEST]: '// checkPresentationConformance(hooks);\n' } } }, []],
    ['a plugin taken off the list with its call', { add: { vorago: withCall }, list: list(without('vorago')) }, []],
    ['a plugin taken off the list without a call', { list: list(without('vorago')) }, ['vorago:no-call']],
    ['an empty list, every plugin with the call', { drop: ALLOWED, list: list([]) }, []],

    ['an entry without a directory', { drop: ['gradus'] }, ['gradus:entry-without-directory']],
    ['neither an entry nor a directory', { drop: ['gradus'], list: list(without('gradus')) }, []],

    ['an entry outside the seven, with the call', { list: list([...ALLOWED, 'zp']) }, ['zp:entry-not-allowed']],
    ['an entry outside the seven does not excuse a missing call',
      { ...zpTest(noCall), list: list([...ALLOWED, 'zp']) }, ['zp:entry-not-allowed', 'zp:no-call']],
    ['shared on the list', { list: list([...ALLOWED, 'shared']) }, ['shared:entry-not-allowed']],

    ['a new plugin directory without a call', { add: { newplug: { 'src/x.cpp': '' } } }, ['newplug:no-call']],
    ['a new plugin directory with the call', { add: { newplug: withCall } }, []],

    ['the list is a bare array', { list: JSON.stringify(ALLOWED) }, ['null:bad-list']],
    ['the list has another key', { list: JSON.stringify({ plugins: ALLOWED, extra: [] }) }, ['null:bad-list']],
    ['the list holds something that is no name', { list: list([...ALLOWED, 7]) }, ['null:bad-list']],
    ['the list names a plugin twice', { list: list([...ALLOWED, 'vorago']) }, ['null:bad-list']],
    ['the list is null', { list: 'null' }, ['null:bad-list']],
    ['the list is no JSON', { list: '{ "plugins": [' }, ['null:bad-list']],
    ['the list file is missing', { list: null }, ['null:bad-list']],
  ];
  let failed = 0;
  for (const [name, o, want] of cases) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-plugin-presentation-'));
    try {
      const write = (relPath, text) => {
        const file = path.join(root, relPath);
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, text);
      };
      const tree = { shared: { 'tests/test_x.cpp': noCall }, zp: o.zp ?? withCall };
      for (const p of ALLOWED) tree[p] = { 'tests/unit/other_test.cpp': noCall };
      Object.assign(tree, o.add);
      for (const p of o.drop ?? []) delete tree[p];
      for (const [plugin, files] of Object.entries(tree)) {
        for (const [file, text] of Object.entries(files)) write(`plugins/${plugin}/${file}`, text);
      }
      if (o.list !== null) write(LIST_FILE, o.list ?? list(ALLOWED));
      const { code, problems } = run(root);
      const got = problems.map((p) => `${p.plugin}:${p.rule}`).sort();
      if (got.join() !== [...want].sort().join() || code !== (want.length > 0 ? 1 : 0)) {
        ++failed;
        console.log(`self-test FAIL: ${name}: want [${want.join(', ')}], got [${got.join(', ')}], exit ${code}`);
      }
    } finally {
      fs.rmSync(root, { recursive: true, force: true });
    }
  }
  console.log(failed ? `lint-plugin-presentation --self-test: ${failed} of ${cases.length} FAILED`
    : `lint-plugin-presentation --self-test: OK - ${cases.length} cases`);
  return failed ? 1 : 0;
}

function main(args) {
  if (args.length === 1 && args[0] === '--self-test') return selfTest();
  let root = path.resolve(__dirname, '..');
  if (args.length === 2 && args[0] === '--root') {
    root = path.resolve(args[1]);
  } else if (args.length > 0) {
    console.error('usage: node tools/lint-plugin-presentation.js [--self-test | --root <dir>]');
    return 2;
  }
  const { code, lines } = run(root);
  for (const line of lines) console.log(line);
  return code;
}

try {
  process.exitCode = main(process.argv.slice(2));
} catch (err) {
  console.error(`lint-plugin-presentation: internal error: ${err.stack || err}`);
  process.exitCode = 2;
}
