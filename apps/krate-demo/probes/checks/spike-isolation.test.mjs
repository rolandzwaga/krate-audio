// Tests for checks/spike-isolation.mjs: the spike C++ carries no plugin knowledge (specs/krate-demo-phase1, T026,
// SC-007). One caught and one clean case per pattern of plan §3.8, run from the same table as `--self-test`, in an
// fs.mkdtemp tree that mirrors the repo layout and holds a fake plugin (plugins/fakeplug/CMakeLists.txt).
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { CASES, RULE_IDS, writeFixtureTree, runCase, scan, targetNames } from './spike-isolation.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const script = path.join(here, 'spike-isolation.mjs');
const repoRoot = path.resolve(here, '..', '..', '..', '..');

let fixtureRoot;
before(() => {
  fixtureRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-spike-isolation-'));
  writeFixtureTree(fixtureRoot);
});
after(() => fs.rmSync(fixtureRoot, { recursive: true, force: true }));

test('the case table has a caught and a clean case for every rule', () => {
  for (const rule of RULE_IDS) {
    assert.ok(CASES.some((c) => c.rule === rule && c.hits > 0), `no caught case for ${rule}`);
    assert.ok(CASES.some((c) => c.rule === rule && c.hits === 0), `no clean case for ${rule}`);
  }
  assert.equal(new Set(CASES.map((c) => c.name)).size, CASES.length, 'case names are unique');
});

test('plugin target names are read from the plugins/ tree at run time', () => {
  const names = targetNames(fixtureRoot);
  for (const name of ['KrateDSP', 'KratePluginsShared', 'fakeplug', 'fakeplug_core', 'fakeplug_dsp']) {
    assert.ok(names.includes(name), `${name} missing from ${names.join(', ')}`);
  }
  assert.ok(!names.includes('shared'), 'the shared directory name is not a plugin target');
});

// Phase 3 plan 3.6: the allowance's clean cases are not vacuous. The fixture declares the Presentation API target and
// header, so the scan sees them and lets them through by name, not because they are missing.
test('the Presentation API allowance is named and narrow', () => {
  assert.ok(targetNames(fixtureRoot).includes('krate_presentation_vst3'), 'targetNames collects krate_presentation_vst3');
  assert.ok(
    fs.existsSync(path.join(fixtureRoot, 'plugins', 'shared', 'src', 'presentation', 'vst3', 'presentation_host_adapter.h')),
    'the fixture holds the presentation header',
  );
  for (const name of [
    'caught include of a plugins/shared/src/preset header (Presentation API allowance)',
    'clean include of the Presentation API host adapter',
    'caught link of KratePluginsShared (Presentation API allowance)',
    'clean link of krate_presentation_vst3',
  ]) {
    assert.ok(CASES.some((c) => c.name === name), `case '${name}' missing`);
  }
});

for (const c of CASES) {
  test(`${c.rule}: ${c.name}`, () => {
    const hits = runCase(fixtureRoot, c);
    assert.equal(hits.length, c.hits, `hits: ${JSON.stringify(hits)}`);
    for (const hit of hits) {
      assert.ok(hit.pattern.startsWith(`${c.rule}:`), `pattern ${hit.pattern} is not rule ${c.rule}`);
      if (c.line !== undefined) assert.equal(hit.line, c.line);
    }
  });
}

test('a hit names the file and its line', () => {
  const hits = runCase(fixtureRoot, {
    rule: 'param-id-arg', name: 'line report', file: 'src', text: 'int a;\n\nauto v = c->getParamNormalized(105);\n', hits: 1,
  });
  assert.equal(hits[0].relPath, 'apps/krate-demo/probes/host-spike/src/case.cpp');
  assert.equal(hits[0].line, 3);
});

test('real tree scans clean', () => {
  const hits = scan({ repoRoot });
  assert.deepEqual(hits.map((h) => `${h.relPath}:${h.line}: ${h.pattern}`), []);
});

test('--self-test exits 0', () => {
  const run = spawnSync(process.execPath, [script, '--self-test'], { encoding: 'utf8' });
  assert.equal(run.status, 0, `stdout:\n${run.stdout}\nstderr:\n${run.stderr}`);
  assert.doesNotMatch(run.stderr, /Warning/);
});

test('the CLI exits 1 and prints relPath:line: pattern on a hit', () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-spike-isolation-cli-'));
  try {
    writeFixtureTree(root);
    const file = path.join(root, 'apps', 'krate-demo', 'probes', 'host-spike', 'src', 'bad.cpp');
    fs.writeFileSync(file, 'void f() { ParamID pid = 1001; }\n');
    const run = spawnSync(process.execPath, [script, '--repo', root], { encoding: 'utf8' });
    assert.equal(run.status, 1);
    assert.match(run.stdout, /^apps\/krate-demo\/probes\/host-spike\/src\/bad\.cpp:1: param-id-decl:/m);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});
