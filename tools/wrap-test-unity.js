#!/usr/bin/env node
// =============================================================================
// wrap-test-unity.js - put a test file's own declarations in a per-file namespace for the unity build
// =============================================================================
//
//   node tools/wrap-test-unity.js [--write] [--check] <file|dir> ...
//
// The test executables are unity builds (cmake/KrateTestUnity.cmake): several test files compile as one translation
// unit, so the header-only DSP engine they share is optimised once per batch instead of once per file (measured on
// five Vorago test files with clang-cl: 28.6 s alone, 13.7 s as one unit). Two test files in one batch must not see
// each other's helpers: a clash (kBlock, bitsOf) fails to compile, and a same-named helper with other parameter types
// could silently win overload resolution. So everything after a file's last #include goes inside
//
//   namespace { namespace KRATE_UNITY_ID {   ...   }} // namespace KRATE_UNITY_ID
//
// where KRATE_UNITY_ID is CMake's per-file UNITY_BUILD_UNIQUE_ID (empty outside a unity build). Lookup from inside a
// file's namespace never reaches a sibling file's namespace. Macros the body defines are #undef'd after it.
//
// A file is left alone (and the unity build then compiles it on its own: krate_test_unity() includes only wrapped
// files) when wrapping it would not be safe:
//   - code, a using-declaration or a using-directive before its last #include (it would stay global and leak into
//     the next file of the batch);
//   - a #define before its last #include (a header-configuration macro that the batch's earlier files never saw);
//   - its last #include sits in a preprocessor conditional that code shares.
//
// Default: dry run listing what would change. --write rewrites the files. --check exits 1 if a file that could be
// wrapped is not (for a lint).

'use strict';
const fs = require('fs');
const path = require('path');

const MARK_OPEN = 'namespace { namespace KRATE_UNITY_ID {';
const args = process.argv.slice(2);
const write = args.includes('--write');
const check = args.includes('--check');
const roots = args.filter((a) => !a.startsWith('--'));
if (roots.length === 0) {
  console.error('usage: node tools/wrap-test-unity.js [--write] [--check] <file|dir> ...');
  process.exit(2);
}

function walk(p, out) {
  const st = fs.statSync(p);
  if (st.isDirectory()) {
    for (const e of fs.readdirSync(p)) walk(path.join(p, e), out);
  } else if (/\.cpp$/.test(p)) out.push(p);
  return out;
}

// Classify each line: 'pp' (preprocessor), 'blank', 'comment', or 'code'. Tracks /* */ blocks and raw strings only
// as far as needed for test files (block comments; raw strings are rare and not at file scope before includes).
function classify(lines) {
  let inBlock = false;
  return lines.map((raw) => {
    let s = raw.trim();
    if (inBlock) {
      const end = s.indexOf('*/');
      if (end < 0) return 'comment';
      inBlock = false;
      s = s.slice(end + 2).trim();
      if (!s) return 'comment';
    }
    if (!s) return 'blank';
    if (s.startsWith('//')) return 'comment';
    if (s.startsWith('/*')) {
      const end = s.indexOf('*/', 2);
      if (end < 0) { inBlock = true; return 'comment'; }
      if (!s.slice(end + 2).trim()) return 'comment';
    }
    if (s.startsWith('#')) return 'pp';
    return 'code';
  });
}

// Namespaces some header declares (the repo's headers, plus the libraries the tests extend). A test file that opens
// one of these at file scope (a friend probe in Krate::DSP::detail, a StringMaker in Catch) must not be wrapped:
// inside the unity namespace the block would declare a new, nested namespace of the same name, so the header's
// friend or template no longer matches it and every later `Krate::` lookup in the file becomes ambiguous.
const HEADER_NAMESPACES = new Set(['std', 'Catch', 'Steinberg', 'VSTGUI', 'ApprovalTests', 'hwy']);
function collectHeaderNamespaces(p) {
  let st;
  try { st = fs.statSync(p); } catch { return; }
  if (st.isDirectory()) {
    for (const e of fs.readdirSync(p)) collectHeaderNamespaces(path.join(p, e));
  } else if (/\.(h|hpp)$/.test(p)) {
    const re = /^\s*namespace\s+([A-Za-z_]\w*)\s*(?:::\s*\w+\s*)*\{/gm;
    const text = fs.readFileSync(p, 'utf8');
    for (let m; (m = re.exec(text));) HEADER_NAMESPACES.add(m[1]);
  }
}
for (const d of ['dsp', 'plugins', 'tests', 'tools']) collectHeaderNamespaces(path.join(__dirname, '..', d));

// A file-scope (column 0) block of a header-declared namespace; aliases (namespace X = ...) are fine.
function reopenedHeaderNamespace(lines, kind) {
  for (let i = 0; i < lines.length; i++) {
    if (kind[i] !== 'code') continue;
    const m = /^namespace\s+([A-Za-z_]\w*)(?:::\w+)*\s*(\{|$)/.exec(lines[i]);
    if (m && HEADER_NAMESPACES.has(m[1])) return { line: i + 1, name: lines[i].replace(/\s*\{.*$/, '').trim() };
  }
  return null;
}

function plan(file) {
  const text = fs.readFileSync(file, 'utf8');
  const eol = text.includes('\r\n') ? '\r\n' : '\n';
  if (!/\b(TEST_CASE|SCENARIO|TEMPLATE_TEST_CASE|TEMPLATE_LIST_TEST_CASE)\s*\(/.test(text)) return { file, skip: 'no test cases' };
  const lines = text.split(/\r?\n/);
  const kind = classify(lines);
  const reopened = reopenedHeaderNamespace(lines, kind);
  if (text.includes(MARK_OPEN)) {
    if (reopened) return { file, bad: `wrapped, but opens header namespace "${reopened.name}" (line ${reopened.line}): restore it unwrapped` };
    return { file, done: true };
  }
  if (reopened) return { file, skip: `opens header namespace "${reopened.name}" at file scope (line ${reopened.line})` };
  const isInclude = (i) => kind[i] === 'pp' && /^\s*#\s*include\b/.test(lines[i]);
  let last = -1;
  for (let i = 0; i < lines.length; i++) if (isInclude(i)) last = i;
  if (last < 0) return { file, skip: 'no #include' };
  for (let i = 0; i < last; i++) {
    if (kind[i] === 'code') return { file, skip: `code before the last #include (line ${i + 1})` };
    if (kind[i] === 'pp' && /^\s*#\s*define\b/.test(lines[i])) return { file, skip: `#define before the last #include (line ${i + 1})` };
  }
  // Preprocessor depth at the last include; the wrapper opens where the depth is back to 0.
  let depth = 0;
  for (let i = 0; i <= last; i++) {
    if (kind[i] !== 'pp') continue;
    if (/^\s*#\s*if/.test(lines[i])) depth++;
    else if (/^\s*#\s*endif\b/.test(lines[i])) depth--;
  }
  let at = last + 1;
  while (depth > 0) {
    if (at >= lines.length) return { file, skip: 'last #include in a conditional that never closes' };
    if (kind[at] === 'code') return { file, skip: `last #include in a conditional shared with code (line ${at + 1})` };
    if (kind[at] === 'pp') {
      if (/^\s*#\s*if/.test(lines[at])) depth++;
      else if (/^\s*#\s*endif\b/.test(lines[at])) depth--;
    }
    at++;
  }
  // Macros the body defines: #undef'd after the namespace so they cannot reach the next file of a batch.
  const macros = [];
  for (let i = at; i < lines.length; i++) {
    const m = kind[i] === 'pp' && /^\s*#\s*define\s+([A-Za-z_]\w*)/.exec(lines[i]);
    if (m && !macros.includes(m[1])) macros.push(m[1]);
  }
  // Drop trailing blank lines so the closing brace sits right after the body.
  let end = lines.length;
  while (end > at && kind[end - 1] === 'blank') end--;
  const open = [
    '',
    '// Unity build: this file\'s declarations stay in its own namespace (tools/wrap-test-unity.js).',
    '#ifndef KRATE_UNITY_ID',
    '#define KRATE_UNITY_ID',
    '#endif',
    MARK_OPEN,
  ];
  const close = ['', '}} // namespace KRATE_UNITY_ID', ...macros.map((m) => `#undef ${m}`)];
  const out = [...lines.slice(0, at), ...open, ...lines.slice(at, end), ...close, ''];
  return { file, text: out.join(eol), macros, at: at + 1 };
}

const files = roots.flatMap((r) => walk(r, []));
let wrapped = 0, already = 0, unwrappable = 0;
const skips = [], bad = [];
for (const f of files) {
  const p = plan(f);
  if (p.done) { already++; continue; }
  if (p.bad) { bad.push(`${f}: ${p.bad}`); continue; }
  if (p.skip) {
    if (p.skip !== 'no test cases') { unwrappable++; skips.push(`${f}: ${p.skip}`); }
    continue;
  }
  wrapped++;
  if (write) fs.writeFileSync(f, p.text);
  else if (!check) console.log(`would wrap ${f} after line ${p.at - 1}${p.macros.length ? ` (#undef ${p.macros.join(' ')})` : ''}`);
}
for (const s of skips) console.log(`left alone: ${s}`);
for (const b of bad) console.log(`WRONG: ${b}`);
console.log(`${write ? 'wrapped' : check ? 'unwrapped but wrappable' : 'would wrap'} ${wrapped}, already wrapped ${already}, left alone ${unwrappable}, wrongly wrapped ${bad.length}`);
if (check && (wrapped > 0 || bad.length > 0)) process.exit(1);
