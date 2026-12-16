// KRATE_PRESENTATION_API option test (Krate Demo Phase 3, T002; FR-110, SC-025; plan
// specs/krate-demo-phase3/plan.md §3.1, §3.3, §7.3 row `presentation-option.test.mjs`). Run, no network:
//   node --test apps/krate-demo/fixture-plugin/tests/*.test.mjs
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:child_process); CMake is started with an
// argument array, never through a shell.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

const REPO_ROOT = path.resolve(import.meta.dirname, '..', '..', '..', '..');
const CMAKE = 'C:/Program Files/CMake/bin/cmake.exe';
const MODULE_PATH = path.join(REPO_ROOT, 'cmake', 'KratePresentationApi.cmake');
const ROOT_CMAKELISTS = path.join(REPO_ROOT, 'CMakeLists.txt');
const FIXTURE_CMAKELISTS = path.join(REPO_ROOT, 'apps', 'krate-demo', 'fixture-plugin', 'CMakeLists.txt');
const SKIPPED_DIRS = new Set(['extern', 'node_modules', '.git']);

function runModule(defines) {
  const result = spawnSync(CMAKE, [...defines, '-P', MODULE_PATH], { cwd: REPO_ROOT, encoding: 'utf8' });
  assert.equal(result.error, undefined, `cmake could not be started: ${result.error}`);
  return result;
}

function readIfExists(file) {
  return fs.existsSync(file) ? fs.readFileSync(file, 'utf8') : null;
}

function stripCmakeComment(line) {
  const hash = line.indexOf('#');
  return hash < 0 ? line : line.slice(0, hash);
}

// Every CMakeLists.txt and *.cmake under the repo, skipping build trees (build*), extern, node_modules and .git.
function cmakeFiles(dir, out = []) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    if (entry.isDirectory()) {
      if (entry.name.startsWith('build') || SKIPPED_DIRS.has(entry.name)) continue;
      cmakeFiles(path.join(dir, entry.name), out);
    } else if (entry.isFile() && (entry.name === 'CMakeLists.txt' || entry.name.endsWith('.cmake'))) {
      out.push(path.join(dir, entry.name));
    }
  }
  return out;
}

test('1: ON on a non-Windows system stops the configure and names Windows-only', () => {
  const r = runModule(['-DKRATE_PRESENTATION_API=ON', '-DWIN32=OFF', '-DCMAKE_SYSTEM_NAME=Linux']);
  assert.notEqual(r.status, 0, `expected a non-zero exit, stdout: ${r.stdout} stderr: ${r.stderr}`);
  assert.match(r.stderr, /Windows-only/);
});

test('2: ON on Windows passes the guard', () => {
  const r = runModule(['-DKRATE_PRESENTATION_API=ON', '-DWIN32=ON', '-DCMAKE_SYSTEM_NAME=Linux']);
  assert.equal(r.status, 0, `expected exit 0, stderr: ${r.stderr}`);
});

test('3: OFF on a non-Windows system passes the guard', () => {
  const r = runModule(['-DKRATE_PRESENTATION_API=OFF', '-DWIN32=OFF', '-DCMAKE_SYSTEM_NAME=Linux']);
  assert.equal(r.status, 0, `expected exit 0, stderr: ${r.stderr}`);
});

test('4: the root CMakeLists.txt declares KRATE_PRESENTATION_API with default OFF', () => {
  const lines = fs.readFileSync(ROOT_CMAKELISTS, 'utf8').split(/\r?\n/);
  const options = lines.filter((l) => l.startsWith('option(KRATE_PRESENTATION_API '));
  assert.equal(options.length, 1, `expected one option(KRATE_PRESENTATION_API ...) line, found ${options.length}`);
  const m = /\s(\w+)\s*\)\s*$/.exec(stripCmakeComment(options[0]));
  assert.ok(m, `no default before ")" in: ${options[0]}`);
  assert.equal(m[1], 'OFF');
});

test('5: the guard module contains FATAL_ERROR', () => {
  const text = readIfExists(MODULE_PATH);
  assert.notEqual(text, null, `${MODULE_PATH} does not exist`);
  assert.match(text, /FATAL_ERROR/);
});

test('6: no CMake file names VSTWORK_BUILD_KRATE_DEMO other than VSTWORK_BUILD_KRATE_DEMO_PROBES', () => {
  const hits = [];
  for (const file of cmakeFiles(REPO_ROOT)) {
    fs.readFileSync(file, 'utf8').split(/\r?\n/).forEach((line, i) => {
      if (/VSTWORK_BUILD_KRATE_DEMO(?!_PROBES)/.test(line)) hits.push(`${path.relative(REPO_ROOT, file)}:${i + 1}`);
    });
  }
  assert.deepEqual(hits, []);
});

test('7: the fixture adds its tests only inside if(VSTWORK_BUILD_TESTS)', () => {
  const text = readIfExists(FIXTURE_CMAKELISTS);
  assert.notEqual(text, null, `${FIXTURE_CMAKELISTS} does not exist (T003 creates it)`);
  const stack = [];
  const placements = [];
  for (const raw of text.split(/\r?\n/)) {
    const line = stripCmakeComment(raw).trim();
    const opened = /^if\s*\((.*)\)$/i.exec(line);
    if (opened) {
      stack.push(opened[1].trim());
    } else if (/^endif\s*\(/i.test(line)) {
      stack.pop();
    } else if (/^add_subdirectory\s*\(\s*tests\s*\)$/i.test(line)) {
      placements.push(stack.includes('VSTWORK_BUILD_TESTS'));
    }
  }
  assert.ok(placements.length > 0, 'no add_subdirectory(tests) line');
  assert.ok(placements.every(Boolean), 'an add_subdirectory(tests) line lies outside if(VSTWORK_BUILD_TESTS)');
});
