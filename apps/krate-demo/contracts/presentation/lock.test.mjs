// The DS11 lock manifest's test (Krate Demo Phase 3, T170; FR-072, FR-075, FR-102, SC-024; plan
// specs/krate-demo-phase3/plan.md §3.11 first bullet and §3.10 "Pending drafts fail the freeze test").
// `v1.lock.json` holds the SHA-256 (after CRLF -> LF) of the 15 wire schemas, presentation_contract.h and
// presentation/vst3/presentation_transport.h. A change to any of them without the DS11 version step (a new major, or
// kApiVersion.minor raised and the lock regenerated with `node apps/krate-demo/contracts/presentation/lib/lock.mjs
// --write` in the same commit) fails here. The check also fails while presentation-api.md holds a
// `<!-- pending: lane ... -->` draft marker.
// Run, no network:
//   node --test "apps/krate-demo/contracts/presentation/*.test.mjs"
// Built-ins only (node:test, node:assert/strict, node:crypto, node:fs, node:os, node:path, node:child_process).

import { test } from 'node:test';
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

import {
  LOCK_RELATIVE_PATH, CONTRACT_HEADER_PATH, TRANSPORT_HEADER_PATH, DOC_RELATIVE_PATH, lockedFiles, buildManifest,
  checkLock, pendingMarkers,
} from './lib/lock.mjs';

const REPO_ROOT = path.resolve(import.meta.dirname, '..', '..', '..', '..');
const MODULE_PATH = path.join(import.meta.dirname, 'lib', 'lock.mjs');

// The 15 wire schemas of FR-070, by stem.
const SCHEMA_STEMS = [
  'cancel-operation', 'clear-all-highlights', 'common', 'element', 'event', 'get-lifecycle-status',
  'get-operation-status', 'get-presentation-capabilities', 'get-presentation-schema', 'get-presentation-state',
  'negotiate-presentation-version', 'perform-presentation-action', 'reset-presentation-state',
  'set-presentation-state', 'state',
];
const SCHEMA_PATHS = SCHEMA_STEMS.map((s) => `apps/krate-demo/contracts/presentation/${s}.schema.json`);

const readManifest = () => JSON.parse(fs.readFileSync(path.join(REPO_ROOT, ...LOCK_RELATIVE_PATH.split('/')), 'utf8'));
const lfSha256 = (rel) => crypto.createHash('sha256')
  .update(fs.readFileSync(path.join(REPO_ROOT, ...rel.split('/')), 'utf8').replaceAll('\r\n', '\n'), 'utf8')
  .digest('hex');

// A temp repo holding copies of every locked file, the document and the real manifest, in the real layout.
function withTempCopy(fn) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-presentation-lock-'));
  try {
    for (const rel of [...lockedFiles(REPO_ROOT), DOC_RELATIVE_PATH, LOCK_RELATIVE_PATH]) {
      const to = path.join(root, ...rel.split('/'));
      fs.mkdirSync(path.dirname(to), { recursive: true });
      fs.copyFileSync(path.join(REPO_ROOT, ...rel.split('/')), to);
    }
    return fn(root);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
}

// Changes one byte of a file in place: the first ASCII letter after the middle is flipped in case.
function flipOneByte(file) {
  const bytes = fs.readFileSync(file);
  let i = Math.floor(bytes.length / 2);
  while (i < bytes.length && !/[A-Za-z]/.test(String.fromCharCode(bytes[i]))) ++i;
  assert.ok(i < bytes.length, `no letter to flip in ${file}`);
  bytes[i] ^= 0x20;
  fs.writeFileSync(file, bytes);
}

test('the manifest exists, with apiVersion {1,0} and one row per locked file', () => {
  const manifest = readManifest();
  assert.deepEqual(manifest.apiVersion, { major: 1, minor: 0 });
  const expected = [...SCHEMA_PATHS, CONTRACT_HEADER_PATH, TRANSPORT_HEADER_PATH].sort();
  assert.deepEqual(manifest.files.map((f) => f.path), expected);
  assert.deepEqual(lockedFiles(REPO_ROOT), expected);
  assert.equal(manifest.files.length, 17);
});

test('every hash equals the file\'s SHA-256 after CRLF -> LF', () => {
  for (const { path: rel, sha256 } of readManifest().files) assert.equal(sha256, lfSha256(rel), rel);
});

test('the real tree passes the lock check', () => {
  assert.deepEqual(checkLock(REPO_ROOT), []);
});

test('buildManifest on the real tree equals the committed manifest', () => {
  assert.deepEqual(buildManifest(REPO_ROOT), readManifest());
});

test('a copy with only its line endings changed to CRLF still passes', () => {
  withTempCopy((root) => {
    for (const rel of lockedFiles(root)) {
      const p = path.join(root, ...rel.split('/'));
      fs.writeFileSync(p, fs.readFileSync(p, 'utf8').replaceAll('\r\n', '\n').replaceAll('\n', '\r\n'));
    }
    assert.deepEqual(checkLock(root), []);
  });
});

for (const [kind, rel] of [
  ['a schema', 'apps/krate-demo/contracts/presentation/common.schema.json'],
  ['the contract header', CONTRACT_HEADER_PATH],
  ['the transport header', TRANSPORT_HEADER_PATH],
]) {
  test(`a one-byte change to ${kind} fails the check, naming the file`, () => {
    withTempCopy((root) => {
      assert.deepEqual(checkLock(root), [], 'the unchanged copy passes');
      flipOneByte(path.join(root, ...rel.split('/')));
      const errors = checkLock(root);
      assert.equal(errors.length, 1, errors.join('\n'));
      assert.match(errors[0], new RegExp(rel.replaceAll('.', '\\.')));
    });
  });
}

test('a new schema file the manifest does not list fails the check', () => {
  withTempCopy((root) => {
    fs.writeFileSync(path.join(root, 'apps', 'krate-demo', 'contracts', 'presentation', 'extra.schema.json'), '{}\n');
    const errors = checkLock(root);
    assert.equal(errors.length, 1, errors.join('\n'));
    assert.match(errors[0], /extra\.schema\.json/);
  });
});

test('a manifest whose apiVersion differs from the header\'s kApiVersion fails the check', () => {
  withTempCopy((root) => {
    const p = path.join(root, ...LOCK_RELATIVE_PATH.split('/'));
    const manifest = JSON.parse(fs.readFileSync(p, 'utf8'));
    manifest.apiVersion = { major: 1, minor: 1 };
    fs.writeFileSync(p, JSON.stringify(manifest, null, 2) + '\n');
    const errors = checkLock(root);
    assert.equal(errors.length, 1, errors.join('\n'));
    assert.match(errors[0], /apiVersion/);
  });
});

test('a missing manifest fails the check', () => {
  withTempCopy((root) => {
    fs.rmSync(path.join(root, ...LOCK_RELATIVE_PATH.split('/')));
    const errors = checkLock(root);
    assert.equal(errors.length, 1, errors.join('\n'));
    assert.match(errors[0], /v1\.lock\.json/);
  });
});

test('a pending draft marker in presentation-api.md fails the check, naming each marker\'s section', () => {
  const doc = [
    '# Krate Presentation API', '', '## Threads', '', 'text', '<!-- pending: lane T -->', 'draft', '',
    '## VST3 transport', '', '### A sub-heading', '<!-- pending: lane W -->', 'draft', '', '## Packaging', '', 'done', '',
  ].join('\r\n');
  assert.deepEqual(pendingMarkers(doc), [
    { line: 6, section: 'Threads', marker: '<!-- pending: lane T -->' },
    { line: 12, section: 'VST3 transport', marker: '<!-- pending: lane W -->' },
  ]);
  withTempCopy((root) => {
    fs.writeFileSync(path.join(root, ...DOC_RELATIVE_PATH.split('/')), doc);
    const errors = checkLock(root);
    assert.equal(errors.length, 2, errors.join('\n'));
    assert.match(errors[0], /presentation-api\.md:6: .*pending: lane T.*"Threads"/);
    assert.match(errors[1], /presentation-api\.md:12: .*pending: lane W.*"VST3 transport"/);
  });
});

test('the real presentation-api.md holds no pending draft marker', () => {
  const text = fs.readFileSync(path.join(REPO_ROOT, ...DOC_RELATIVE_PATH.split('/')), 'utf8');
  assert.deepEqual(pendingMarkers(text), []);
});

test('the CLI exits 0 on the real tree and 1 naming the file on a changed copy', () => {
  const ok = spawnSync(process.execPath, [MODULE_PATH, REPO_ROOT], { encoding: 'utf8' });
  assert.equal(ok.status, 0, ok.stdout + ok.stderr);
  withTempCopy((root) => {
    flipOneByte(path.join(root, ...TRANSPORT_HEADER_PATH.split('/')));
    const r = spawnSync(process.execPath, [MODULE_PATH, root], { encoding: 'utf8' });
    assert.equal(r.status, 1, r.stdout + r.stderr);
    assert.match(r.stdout + r.stderr, /presentation_transport\.h/);
  });
});

test('the CLI --write writes a manifest that the check then accepts', () => {
  withTempCopy((root) => {
    fs.rmSync(path.join(root, ...LOCK_RELATIVE_PATH.split('/')));
    const w = spawnSync(process.execPath, [MODULE_PATH, '--write', root], { encoding: 'utf8' });
    assert.equal(w.status, 0, w.stdout + w.stderr);
    assert.deepEqual(checkLock(root), []);
    assert.deepEqual(JSON.parse(fs.readFileSync(path.join(root, ...LOCK_RELATIVE_PATH.split('/')), 'utf8')),
      readManifest());
  });
});
