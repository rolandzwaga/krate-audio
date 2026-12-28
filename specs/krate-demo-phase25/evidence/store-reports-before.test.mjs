// Tests for store-reports-before.mjs (specs/krate-demo-phase25 tasks.md T001; plan 7.3; SC-008).
// Run: node --test specs/krate-demo-phase25/evidence/store-reports-before.test.mjs
// Every case works on a planted copy of the application's demo-file folders below the temporary directory.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { main } from './store-reports-before.mjs';

const REAL_FIXTURES = fileURLToPath(new URL('../../../apps/krate-demo/tests/fixtures/demo-files/', import.meta.url));
const FIXTURES = 'tests/fixtures/demo-files';
const sha256 = (bytes) => createHash('sha256').update(bytes).digest('hex');
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));

function write(dir, name, text) {
  const file = path.join(dir, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, text);
}

/** A planted application folder with the five snapshots, the invented plugin's documents and no demo file. */
function plant(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p25-before-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const appDir = path.join(dir, 'app');
  for (const file of [
    'example/plugin-metadata.json', 'example/plugin-build.json', 'example/presentation-schema.json',
    'example/presentation/schema.json', 'example/presentation/capabilities.json', 'fixture-reference/plugin-metadata.json',
    'profundum/plugin-metadata.json', 'profundum/plugin-metadata-presentation.json', 'seraphis/plugin-metadata.json',
  ]) {
    write(appDir, `${FIXTURES}/${file}`, fs.readFileSync(path.join(REAL_FIXTURES, file)));
  }
  const lines = [];
  const outDir = path.join(dir, 'reports-before');
  return { appDir, outDir, lines, run: () => main({ appDir, outDir, print: (line) => lines.push(line) }) };
}

// The schema refuses it, which is no obstacle: a report with findings is stored like any other.
const DEMO = '{ "schemaVersion": 1 }\n';

const filesBelow = (dir) => fs.readdirSync(dir, { recursive: true, withFileTypes: true })
  .filter((e) => e.isFile()).map((e) => path.relative(dir, path.join(e.parentPath, e.name)).replaceAll('\\', '/')).sort();

test('refuses with 2 and writes nothing when the target folder exists', (t) => {
  const { appDir, outDir, lines, run } = plant(t);
  write(appDir, `${FIXTURES}/rules/some_rule/accept.json`, DEMO);
  write(outDir, 'kept.txt', 'kept\n');
  assert.equal(run(), 2);
  assert.deepEqual(filesBelow(outDir), ['kept.txt']);
  assert.match(lines.at(-1), /^store-reports-before: refused: .*reports-before exists/);
});

test('the index entry of a planted demo file holds path, SHA-256, snapshot name and the needed context', (t) => {
  const { appDir, outDir, lines, run } = plant(t);
  const rule = `${FIXTURES}/rules/some_rule`;
  write(appDir, `${rule}/accept.json`, DEMO);
  write(appDir, `${rule}/reject.json`, 'no JSON\n');
  write(appDir, `${rule}/expect.json`, '{ "path": "" }\n');
  write(appDir, `${rule}/context.json`, JSON.stringify({
    presentationSchema: 'example/presentation/schema.json',
    reject: {
      pluginBuild: { pluginVersion: '9.9.9.9', bundleSha256: 'ab'.repeat(32) },
      presentationSchema: 'example/presentation-schema.json',
    },
  }));
  write(appDir, 'authoring/examples/seraphis/action-wait.json', DEMO);
  assert.equal(run(), 0);

  const index = readJson(path.join(outDir, 'index.json'));
  const entry = (file) => index.files.find((f) => f.path === file);
  assert.equal(index.files.length, 3);
  assert.deepEqual(entry(`${rule}/accept.json`), {
    path: `${rule}/accept.json`,
    sha256: sha256(DEMO),
    snapshot: 'example',
    report: `reports/${rule}/accept.json`,
    context: {
      pluginBuild: { pluginVersion: '1.2.0.0', bundleSha256: '5e'.repeat(32) }, // example/plugin-build.json
      presentationSchema: `${FIXTURES}/example/presentation/schema.json`,
    },
  });
  assert.deepEqual(entry(`${rule}/reject.json`).context, {
    pluginBuild: { pluginVersion: '9.9.9.9', bundleSha256: 'ab'.repeat(32) },
    presentationSchema: `${FIXTURES}/example/presentation-schema.json`,
  });
  const example = entry('authoring/examples/seraphis/action-wait.json');
  assert.equal(example.snapshot, 'seraphis');
  assert.deepEqual(example.context, {
    pluginBuild: 'snapshot', presentationSchema: 'snapshot', presentationCapabilities: 'snapshot',
  });

  // The reports are those of the listed files against the listed snapshots, and the snapshots are byte copies.
  for (const file of index.files) {
    const report = readJson(path.join(outDir, file.report));
    assert.equal(report.demoFile.sha256, file.sha256);
    assert.equal(report.snapshot.sha256, index.snapshots.find((s) => s.name === file.snapshot).sha256);
  }
  assert.equal(readJson(path.join(outDir, entry(`${rule}/reject.json`).report)).pluginBuild.pluginVersion, '9.9.9.9');
  assert.deepEqual(index.snapshots.map((s) => s.name),
    ['example', 'fixture-reference', 'profundum', 'profundum-presentation', 'seraphis']);
  for (const s of index.snapshots) {
    const copy = fs.readFileSync(path.join(outDir, 'snapshots', `${s.name}.json`));
    assert.deepEqual(copy, fs.readFileSync(path.join(appDir, s.path)));
    assert.equal(sha256(copy), s.sha256);
  }
  assert.equal(lines.at(-1), 'store-reports-before: wrote 3 reports and 5 snapshots');
});

test('rules/midi_type_not_supported/ is left out', (t) => {
  const { appDir, outDir, run } = plant(t);
  write(appDir, `${FIXTURES}/rules/midi_type_not_supported/accept.json`, DEMO);
  write(appDir, `${FIXTURES}/rules/some_rule/accept.json`, DEMO);
  assert.equal(run(), 0);
  const index = readJson(path.join(outDir, 'index.json'));
  assert.deepEqual(index.files.map((f) => f.path), [`${FIXTURES}/rules/some_rule/accept.json`]);
  assert.deepEqual(filesBelow(path.join(outDir, 'reports')), [`${FIXTURES}/rules/some_rule/accept.json`]);
});

test('a file it cannot place stops it with 2 before anything is written', (t) => {
  const { appDir, outDir, lines, run } = plant(t);
  write(appDir, `${FIXTURES}/unknown-folder/demo.json`, DEMO);
  assert.equal(run(), 2);
  assert.equal(fs.existsSync(outDir), false);
  assert.match(lines.at(-1), /^store-reports-before: refused: .*unknown-folder\/demo\.json/);
});
