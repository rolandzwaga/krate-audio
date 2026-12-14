// Tests for lib/scan.mjs: the comment stripper, the file walker and scanFiles (specs/krate-demo-phase1, T003).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { stripComments, walk, scanFiles } from './lib/scan.mjs';

const lineCount = (s) => s.split('\n').length;

function makeTree(t, files) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-scan-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  for (const [rel, text] of Object.entries(files)) {
    const full = path.join(root, ...rel.split('/'));
    fs.mkdirSync(path.dirname(full), { recursive: true });
    fs.writeFileSync(full, text);
  }
  return root;
}

test('stripComments removes a js line comment and keeps its newline', () => {
  assert.equal(stripComments('a // x\nb', 'js'), 'a \nb');
});

test('stripComments removes a C++ block comment and preserves the line count', () => {
  assert.equal(stripComments('int a; /* x */\nint b;', 'cpp'), 'int a;  \nint b;');
  const multi = 'int a; /* x\ny\nz */ int b;\nint c;';
  const code = stripComments(multi, 'cpp');
  assert.equal(code, 'int a; \n\n int b;\nint c;');
  assert.equal(lineCount(code), lineCount(multi));
  // A one-line block comment between two tokens leaves them separated.
  assert.equal(stripComments('ParamID/* x */id = 0;', 'cpp'), 'ParamID id = 0;');
});

test('stripComments keeps a // inside a string literal', () => {
  const js = 'const u = "http:" + "//x";';
  assert.equal(stripComments(js, 'js'), js);
  assert.equal(stripComments("const a = '//'; const b = `//${c}`; // d", 'js'),
    "const a = '//'; const b = `//${c}`; ");
  assert.equal(stripComments('const e = "a\\"//b"; // c', 'js'), 'const e = "a\\"//b"; ');
  assert.equal(stripComments('std::string u = "a//b /* c */"; // d', 'cpp'), 'std::string u = "a//b /* c */"; ');
});

test('stripComments keeps # lines in js and C++', () => {
  assert.equal(stripComments('#include <a>\n#define X 1 // c', 'cpp'), '#include <a>\n#define X 1 ');
  const js = '#!/usr/bin/env node\nclass A { #p = 1; }';
  assert.equal(stripComments(js, 'js'), js);
});

test('stripComments treats a C++ digit separator as code, a char literal as a string', () => {
  assert.equal(stripComments("int n = 1'000; // c\nchar s = '/'; // d", 'cpp'), "int n = 1'000; \nchar s = '/'; ");
  assert.equal(stripComments("auto q = u8'\"'; // e", 'cpp'), "auto q = u8'\"'; ");
});

test('stripComments keeps a js regex literal and tells it from a division', () => {
  assert.equal(stripComments('const r = /https?:\\/\\//; // c', 'js'), 'const r = /https?:\\/\\//; ');
  assert.equal(stripComments('const q = /["\'/]/; x // c', 'js'), 'const q = /["\'/]/; x ');
  assert.equal(stripComments('const d = a / b / c; // e', 'js'), 'const d = a / b / c; ');
  assert.equal(stripComments('return /a/.test(s); // f', 'js'), 'return /a/.test(s); ');
});

test('stripComments removes CMake # comments, keeps # inside a quoted argument', () => {
  assert.equal(stripComments('set(A 1) # c\nmessage("# not a comment")', 'cmake'),
    'set(A 1) \nmessage("# not a comment")');
  const bracket = 'set(B 2)\n#[[ x\ny ]] project(p)';
  const code = stripComments(bracket, 'cmake');
  assert.equal(code, 'set(B 2)\n\n project(p)');
  assert.equal(lineCount(code), lineCount(bracket));
});

test('stripComments returns json unchanged', () => {
  const json = '{ "u": "a//b", "c": "/* x */" }';
  assert.equal(stripComments(json, 'json'), json);
});

test('stripComments refuses an unknown language', () => {
  assert.throws(() => stripComments('x', 'python'), /unknown language/);
});

test('walk returns the matching files sorted', (t) => {
  const root = makeTree(t, {
    'b.mjs': '', 'a.js': '', 'CMakeLists.txt': '', 'sub/c.mjs': '', 'sub/d.txt': '', 'sub/CMakeLists.txt': '',
  });
  const got = walk(root, { exts: ['.mjs', '.js', 'CMakeLists.txt'] });
  const want = ['CMakeLists.txt', 'a.js', 'b.mjs', 'sub/CMakeLists.txt', 'sub/c.mjs']
    .map((rel) => path.join(root, ...rel.split('/')));
  assert.deepEqual(got, want);
});

test('walk throws when a node_modules directory is under a scan root, without listing its files', (t) => {
  const root = makeTree(t, { 'a.mjs': '', 'sub/node_modules/x.mjs': '' });
  assert.throws(() => walk(root, { exts: ['.mjs'] }), (err) => {
    assert.ok(err instanceof Error);
    assert.match(err.message, /node_modules must not exist/);
    assert.ok(err.message.includes(path.join(root, 'sub', 'node_modules')));
    return true;
  });
});

test('scanFiles yields relPath with forward slashes, text and comment-stripped code', (t) => {
  const repoRoot = makeTree(t, {
    'apps/x/a.mjs': 'const a = 1; // c\n',
    'apps/x/deep/b.h': '#define B 1 // c\n',
    'apps/x/CMakeLists.txt': '# c\nproject(x)\n',
    'apps/x/notes.md': '// not scanned\n',
    'ev/c.json': '{ "u": "a//b" }\n',
    'other/d.mjs': 'const d = 1;\n',
  });
  const got = scanFiles({ repoRoot, roots: ['apps/x', 'ev'], exts: ['.mjs', '.h', '.json', 'CMakeLists.txt'] });
  assert.deepEqual(got, [
    { relPath: 'apps/x/CMakeLists.txt', text: '# c\nproject(x)\n', code: '\nproject(x)\n' },
    { relPath: 'apps/x/a.mjs', text: 'const a = 1; // c\n', code: 'const a = 1; \n' },
    { relPath: 'apps/x/deep/b.h', text: '#define B 1 // c\n', code: '#define B 1 \n' },
    { relPath: 'ev/c.json', text: '{ "u": "a//b" }\n', code: '{ "u": "a//b" }\n' },
  ]);
});
