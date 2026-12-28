#!/usr/bin/env node
//
// lint-option-menu-popup.js
// =============================================================================
// A COptionMenu popped up from code must take its pick in a completion
// callback, never by reading getCurrentIndex() / getLastResult() after
// popup() returns.
//
// Why a lint: popup() only BLOCKS where the platform menu is native and modal
// (Windows, macOS). On Linux VSTGUI always uses its own GenericOptionMenu
// (x11frame.cpp / waylandframe.cpp createPlatformOptionMenu), and so does any
// frame given setupGenericOptionMenu(true): popup() returns at once and the pick
// arrives later through the callback. Code that read the index right after
// popup() saw the old value and dropped every pick, on Linux only. A user
// reported exactly that for Gradus's sequencer lanes (Probability, Steps,
// Speed, Chords, Inversion: plugins/shared/src/ui/arp_*.h, 2026-11-29), which
// no Windows test could see, since a headless test frame has no platform menu
// at all.
//
// Rule: in plugins/*/src and apps/krate-demo/fixture-plugin/src, every member call `->popup(` / `.popup(` passes a
// callback: COptionMenu::popup(frame, where, callback) takes 3 arguments and
// popup(callback) takes 1, so a call with 0 or 2 arguments is a violation.
//
// Usage:
//   node tools/lint-option-menu-popup.js              # report, exit 1 on violations
//   node tools/lint-option-menu-popup.js --self-test  # check the rule on fixtures
//
// Exit codes: 0 = clean, 1 = violations found, 2 = internal error.
// =============================================================================

const fs = require('fs');
const os = require('os');
const path = require('path');

const REPO_ROOT = path.resolve(__dirname, '..');
// The Krate Demo fixture plugin (specs/krate-demo-phase3, FR-084): VSTGUI editor code outside plugins/.
const FIXTURE_SRC = path.join('apps', 'krate-demo', 'fixture-plugin', 'src');

function sourcesUnder(dir) {
  const out = [];
  if (!fs.existsSync(dir)) return out;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) out.push(...sourcesUnder(full));
    else if (/\.(h|hpp|cpp|mm)$/.test(entry.name)) out.push(full);
  }
  return out;
}

/// Comments and string literals blanked, keeping offsets and newlines, so neither can fake or hide a call.
function stripCommentsAndStrings(text) {
  return text
    .replace(/\/\*[\s\S]*?\*\//g, (m) => m.replace(/[^\n]/g, ' '))
    .replace(/\/\/[^\n]*/g, (m) => ' '.repeat(m.length))
    .replace(/"(?:[^"\\\n]|\\.)*"/g, (m) => ' '.repeat(m.length));
}

/// The number of top-level arguments of the call whose '(' is at `open`, or -1 if it never closes.
function argumentCount(code, open) {
  let depth = 0;
  let args = 0;
  let sawToken = false;
  for (let i = open; i < code.length; i++) {
    const c = code[i];
    if (c === '(' || c === '[' || c === '{') {
      depth++;
      if (depth > 1) sawToken = true;
    } else if (c === ')' || c === ']' || c === '}') {
      depth--;
      if (depth === 0) return sawToken ? args + 1 : 0;
    } else if (depth === 1) {
      if (c === ',') args++;
      else if (!/\s/.test(c)) sawToken = true;
    }
  }
  return -1;
}

/// Violations in one file's text: [{line, args}].
function lintText(text) {
  const code = stripCommentsAndStrings(text);
  const problems = [];
  const call = /(?:->|\.)\s*popup\s*\(/g;
  for (let m = call.exec(code); m; m = call.exec(code)) {
    const open = m.index + m[0].length - 1;
    const args = argumentCount(code, open);
    if (args === 0 || args === 2) {
      problems.push({ line: code.slice(0, m.index).split('\n').length, args });
    }
  }
  return problems;
}

/// The sources the rule covers under a repository root.
function sourceFiles(root) {
  const pluginsDir = path.join(root, 'plugins');
  return fs
    .readdirSync(pluginsDir, { withFileTypes: true })
    .filter((e) => e.isDirectory())
    .flatMap((e) => sourcesUnder(path.join(pluginsDir, e.name, 'src')))
    .concat(sourcesUnder(path.join(root, FIXTURE_SRC)));
}

function main() {
  const files = sourceFiles(REPO_ROOT);
  let failures = 0;
  for (const file of files) {
    for (const p of lintText(fs.readFileSync(file, 'utf8'))) {
      failures++;
      console.error(`${path.relative(REPO_ROOT, file).replace(/\\/g, '/')}:${p.line}: COptionMenu popup with ` +
        `${p.args} argument(s) and no completion callback; take the pick in the callback ` +
        '(popup(frame, where, [](COptionMenu* m) { ... })): on Linux popup() returns before the user picks');
    }
  }
  if (failures > 0) {
    console.error(`\nlint-option-menu-popup: ${failures} popup(s) read their pick synchronously.`);
    process.exit(1);
  }
  console.log(`lint-option-menu-popup: OK - ${files.length} files, every option menu popup takes a callback`);
}

function selfTest() {
  const cases = [
    ['frame form without a callback', 'menu->popup(frame, where);\nint i = menu->getCurrentIndex();', 1],
    ['getFrame() form without a callback', 'menu->popup(getFrame(), frameWhere);', 1],
    ['no-argument form', 'menu.popup();', 1],
    ['frame form with a lambda', 'menu->popup(getFrame(), p, [this](VSTGUI::COptionMenu* m) { use(m, a, b); });', 0],
    ['callback-only form', 'menu->popup([](VSTGUI::COptionMenu* m) { take(m); });', 0],
    ['a nested call as an argument is one argument', 'menu->popup(frame, offset(a, b), onPick);', 0],
    ['a comment naming the old call is fine', '// menu->popup(frame, where); read the index after\nx();', 0],
    ['a string naming the old call is fine', 'log("menu->popup(frame, where)");', 0],
    ['two violations on two lines', 'a->popup(f, w);\nb->popup(f, w);', 2],
  ];
  let failed = 0;
  for (const [name, text, expected] of cases) {
    const got = lintText(text).length;
    if (got !== expected) {
      failed++;
      console.error(`self-test FAILED: ${name}: expected ${expected} violation(s), got ${got}`);
    }
  }
  // The Krate Demo fixture plugin's sources are scanned too (FR-084): a violation there must fail.
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'lint-option-menu-popup-'));
  try {
    fs.mkdirSync(path.join(tmp, 'plugins'));
    const fixtureSrc = path.join(tmp, FIXTURE_SRC);
    fs.mkdirSync(fixtureSrc, { recursive: true });
    fs.writeFileSync(path.join(fixtureSrc, 'fixture_popup.cpp'), 'void f() { menu->popup(frame, where); }\n');
    const got = sourceFiles(tmp).reduce((n, f) => n + lintText(fs.readFileSync(f, 'utf8')).length, 0);
    if (got !== 1) {
      failed++;
      console.error(`self-test FAILED: a popup without a callback under ${FIXTURE_SRC}: expected 1 violation(s), got ${got}`);
    }
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
  const total = cases.length + 1;
  if (failed > 0) {
    console.error(`lint-option-menu-popup --self-test: ${failed} of ${total} case(s) failed`);
    process.exit(1);
  }
  console.log(`lint-option-menu-popup --self-test: OK - ${total} cases`);
}

try {
  if (process.argv.includes('--self-test')) selfTest();
  else main();
} catch (err) {
  console.error(`lint-option-menu-popup: internal error: ${err.stack || err}`);
  process.exit(2);
}
