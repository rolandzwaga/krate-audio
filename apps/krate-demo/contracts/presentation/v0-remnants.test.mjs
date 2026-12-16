// The v0-remnant check's self-test (Krate Demo Phase 3, T150; FR-074, SC-004; plan specs/krate-demo-phase3/plan.md
// §3.11 second bullet). Every remnant below is built at run time from pieces and from the byte array the module
// exports, so this file holds no literal v0 URN, v0 def name or v0 UUID byte string and passes its own check.
// Run, no network:
//   node --test "apps/krate-demo/contracts/presentation/*.test.mjs"
// Built-ins only (node:test, node:assert/strict, node:fs, node:os, node:path, node:child_process).
//
// The real-tree case is red until T153: the v0 schemas, header constants and document text are replaced by
// T151 to T153 (specs/krate-demo-phase3/tasks.md T150 "EXPECTED RED").

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

import { scan, SCAN_ROOTS, V0_UUID_BYTES, DOC_RELATIVE_PATH } from './lib/v0-remnants.mjs';

const REPO_ROOT = path.resolve(import.meta.dirname, '..', '..', '..', '..');
const MODULE_PATH = path.join(import.meta.dirname, 'lib', 'v0-remnants.mjs');
const TEST_PATH = import.meta.filename;

// The remnants, assembled at run time.
const URN_REMNANT = ['urn:krate-demo:presentation', ':v', '0:', 'common.schema.json'].join('');
const DEF_REMNANT = ['"apiVersion', 'V', '0": {}'].join('');
const hex2 = (b) => b.toString(16).padStart(2, '0');
const CPP_BYTES = V0_UUID_BYTES.map((b) => '0x' + hex2(b));
// presentation_contract.h:27 as written: four spaces, the 16 bytes, the closing brace.
const HEADER_LINE = '    ' + CPP_BYTES.join(', ') + '};';
const CONTIGUOUS = V0_UUID_BYTES.map(hex2).join('');
const HYPHENATED = [
  CONTIGUOUS.slice(0, 8), CONTIGUOUS.slice(8, 12), CONTIGUOUS.slice(12, 16), CONTIGUOUS.slice(16, 20),
  CONTIGUOUS.slice(20),
].join('-').toUpperCase();
// The DECLARE_CLASS_IID form of the same 16 bytes (presentation/vst3/presentation_transport.h:50).
const IID_FORM = [0, 8, 16, 24].map((i) => '0x' + CONTIGUOUS.slice(i, i + 8)).join(', ');

function withTempRepo(files, fn) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-v0-remnants-'));
  try {
    for (const [rel, text] of Object.entries(files)) {
      const p = path.join(root, ...rel.split('/'));
      fs.mkdirSync(path.dirname(p), { recursive: true });
      fs.writeFileSync(p, text);
    }
    return fn(root);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
}

const scanFiles = (files) => withTempRepo(files, (root) => scan(root));
const hitFiles = (hits) => hits.map((h) => h.file);

test('the scanned trees are exactly the five of FR-074', () => {
  assert.deepEqual(SCAN_ROOTS, ['apps/krate-demo', 'plugins', 'tests', 'tools', 'specs/krate-demo/contracts']);
});

test('a clean tree has no hit', () => {
  const hits = scanFiles({
    'apps/krate-demo/contracts/presentation/common.schema.json': '{ "$id": "urn:krate-demo:presentation:v1:common" }\n',
    'plugins/shared/src/presentation/presentation_contract.h': '    0x01, 0x02};\n',
  });
  assert.deepEqual(hits, []);
});

for (const root of SCAN_ROOTS) {
  test(`a seeded URN remnant under ${root}/ fails`, () => {
    const rel = `${root}/seed/remnant.json`;
    const hits = scanFiles({ [rel]: `{\n  "$ref": "${URN_REMNANT}"\n}\n` });
    assert.equal(hits.length, 1, JSON.stringify(hits));
    assert.equal(hits[0].file, rel);
    assert.equal(hits[0].line, 2);
    assert.equal(hits[0].pattern, 'urn');
  });

  test(`a seeded def-name remnant under ${root}/ fails`, () => {
    const rel = `${root}/remnant.md`;
    const hits = scanFiles({ [rel]: `text\n\n${DEF_REMNANT}\n` });
    assert.equal(hits.length, 1, JSON.stringify(hits));
    assert.equal(hits[0].file, rel);
    assert.equal(hits[0].line, 3);
    assert.equal(hits[0].pattern, 'def-name');
  });
}

test('a remnant outside the five trees is not read', () => {
  const hits = scanFiles({
    'specs/krate-demo/probes/results.md': `${URN_REMNANT}\n`,
    'docs/remnant.md': `${DEF_REMNANT}\n`,
    'dsp/remnant.h': `${HEADER_LINE}\n`,
  });
  assert.deepEqual(hits, []);
});

test('a remnant under specs/krate-demo-phase2/ (and every phase directory) is ignored', () => {
  const hits = scanFiles({
    'specs/krate-demo-phase2/plan.md': `${URN_REMNANT}\n${DEF_REMNANT}\n${CONTIGUOUS}\n`,
    'specs/krate-demo-phase3/evidence/records/odr-search.md': `${HEADER_LINE}\n`,
  });
  assert.deepEqual(hits, []);
});

function apiDoc(changesBody, transportBody) {
  return [
    '# Krate Presentation API', '', '## Versioning', '', 'clean', '',
    '## Changes from v0', '', changesBody, '', '### A sub-heading inside the section', '', changesBody, '',
    '## VST3 transport', '', transportBody, '',
  ].join('\n');
}

test('a remnant inside "Changes from v0" of presentation-api.md is ignored', () => {
  const row = `| P3-01 | ${URN_REMNANT} | ${DEF_REMNANT} | ${CONTIGUOUS} | ${HYPHENATED} |`;
  const hits = scanFiles({ [DOC_RELATIVE_PATH]: apiDoc(row, 'clean') });
  assert.deepEqual(hits, []);
});

test('a remnant in the section after "Changes from v0" fails, on its own line', () => {
  const doc = apiDoc('clean', `see ${URN_REMNANT}`);
  const hits = scanFiles({ [DOC_RELATIVE_PATH]: doc });
  assert.equal(hits.length, 1, JSON.stringify(hits));
  assert.equal(hits[0].file, DOC_RELATIVE_PATH);
  assert.equal(hits[0].line, doc.split('\n').findIndex((l) => l.startsWith('see ')) + 1);
});

test('"Changes from v0" is skipped only in presentation-api.md', () => {
  const rel = 'specs/krate-demo/contracts/other.md';
  const hits = scanFiles({ [rel]: apiDoc(URN_REMNANT, 'clean') });
  assert.equal(hits.length, 2, JSON.stringify(hits));
  assert.deepEqual(hitFiles(hits), [rel, rel]);
});

test('the exact header line of presentation_contract.h:27 in a .h fails', () => {
  const rel = 'plugins/shared/src/presentation/presentation_contract.h';
  const text = [
    '#pragma once', 'inline constexpr std::array<std::uint8_t, 16> kPresentationInterfaceUuid = {', HEADER_LINE, '',
  ].join('\n');
  const hits = scanFiles({ [rel]: text });
  assert.equal(hits.length, 1, JSON.stringify(hits));
  assert.equal(hits[0].file, rel);
  assert.equal(hits[0].line, 3);
  assert.equal(hits[0].pattern, 'uuid-cpp');
});

test('the same bytes split across two lines fail', () => {
  const rel = 'tests/split.h';
  const text = ['// x', 'static const unsigned char k[] = {', '    ' + CPP_BYTES.slice(0, 7).join(', ') + ',',
    '    ' + CPP_BYTES.slice(7).join(',') + '};', ''].join('\r\n');
  const hits = scanFiles({ [rel]: text });
  assert.equal(hits.length, 1, JSON.stringify(hits));
  assert.equal(hits[0].line, 3);
  assert.equal(hits[0].pattern, 'uuid-cpp');
});

test('the C++ byte form matches in upper case', () => {
  const hits = scanFiles({ 'tools/upper.h': HEADER_LINE.toUpperCase().replaceAll('0X', '0x') + '\n' });
  assert.equal(hits.length, 1, JSON.stringify(hits));
});

test('the contiguous form in a .md fails, in either case and with UUID hyphens', () => {
  const hits = scanFiles({
    'specs/krate-demo/contracts/a.md': `id ${CONTIGUOUS}\n`,
    'specs/krate-demo/contracts/b.md': `id ${CONTIGUOUS.toUpperCase()}\n`,
    'specs/krate-demo/contracts/c.md': `id {${HYPHENATED}}\n`,
  });
  assert.deepEqual(hitFiles(hits).sort(), [
    'specs/krate-demo/contracts/a.md', 'specs/krate-demo/contracts/b.md', 'specs/krate-demo/contracts/c.md',
  ]);
  for (const h of hits) assert.equal(h.pattern, 'uuid-contiguous');
});

test('the DECLARE_CLASS_IID form of the v0 UUID fails', () => {
  const rel = 'plugins/shared/src/presentation/vst3/presentation_transport.h';
  const hits = scanFiles({ [rel]: `DECLARE_CLASS_IID(IPresentationTransport, ${IID_FORM})\n` });
  assert.equal(hits.length, 1, JSON.stringify(hits));
  assert.equal(hits[0].pattern, 'uuid-iid');
});

test('node_modules and build directories are skipped', () => {
  const hits = scanFiles({
    'apps/krate-demo/contracts/node_modules/pkg/index.js': `${URN_REMNANT}\n`,
    'apps/krate-demo/host/build/out.txt': `${DEF_REMNANT}\n`,
    'tools/build/x.h': `${HEADER_LINE}\n`,
  });
  assert.deepEqual(hits, []);
});

test('a binary file is not read as text', () => {
  const hits = scanFiles({ 'plugins/x/resources/image.png': Buffer.concat([Buffer.from([0, 1, 2]),
    Buffer.from(URN_REMNANT)]) });
  assert.deepEqual(hits, []);
});

test("the check's own source and test do not match it", () => {
  const files = {
    'apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs': fs.readFileSync(MODULE_PATH),
    'apps/krate-demo/contracts/presentation/v0-remnants.test.mjs': fs.readFileSync(TEST_PATH),
  };
  assert.deepEqual(scanFiles(files), []);
});

test('the CLI exits 1 naming each hit, and 0 on a clean tree', () => {
  withTempRepo({ 'tools/seed.txt': `ok\n${URN_REMNANT}\n` }, (root) => {
    const r = spawnSync(process.execPath, [MODULE_PATH, root], { encoding: 'utf8' });
    assert.equal(r.status, 1, r.stdout + r.stderr);
    assert.match(r.stdout + r.stderr, /tools\/seed\.txt:2/);
  });
  withTempRepo({ 'tools/seed.txt': 'ok\n' }, (root) => {
    const r = spawnSync(process.execPath, [MODULE_PATH, root], { encoding: 'utf8' });
    assert.equal(r.status, 0, r.stdout + r.stderr);
  });
});

// EXPECTED RED until T153 (T151 to T153 replace the v0 identity in the live trees).
test('the real tree holds no v0 remnant', () => {
  const hits = scan(REPO_ROOT);
  assert.deepEqual(hits.map((h) => `${h.file}:${h.line} (${h.pattern})`), []);
});
