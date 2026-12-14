// Tests for check-records.mjs (specs/krate-demo-phase1 FR-072, SC-004, SC-026, SC-027; plan §3.8 and §7; task T028).
// The fixtures live in check-records.mjs (FIXTURES), so `--self-test` and this file run the same table. Each fixture is
// written to an fs.mkdtemp directory and checked through the file API and the CLI, as `--results`, `--hosting`,
// `--repo`. Fixture URLs are built from fragments (tasks.md rule 5).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import {
  FIXTURES, fixtureTexts, checkRecords, checkRecordFiles, parseResults, parseHosting, parseArgs, selfTest, Q1_VERDICTS,
} from './check-records.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const SCRIPT = path.join(HERE, 'check-records.mjs');
const REAL_REPO = path.resolve(HERE, '..', '..', '..', '..');
const SDK_CITATION = 'extern/vst3sdk/public.sdk/source/vst/hosting/plugprovider.h:47';

function tempDir(t, prefix = 'krate-demo-check-records-') {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), prefix));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  return dir;
}

function writeFixture(t, fixture) {
  const dir = tempDir(t);
  const { resultsText, hostingText } = fixtureTexts(fixture);
  const resultsPath = path.join(dir, 'results.md');
  const hostingPath = path.join(dir, 'hosting.md');
  fs.writeFileSync(resultsPath, resultsText);
  fs.writeFileSync(hostingPath, hostingText);
  return { dir, resultsPath, hostingPath };
}

const byId = (id) => {
  const f = FIXTURES.find((x) => x.id === id);
  assert.ok(f, `fixture ${id} exists`);
  return f;
};

const runCli = (args) => spawnSync(process.execPath, [SCRIPT, ...args], { encoding: 'utf8' });

test('the fixture table holds the passing pair and every failing fixture (a) to (y) of plan §7', () => {
  const ids = FIXTURES.map((f) => f.id);
  assert.ok(ids.includes('pass'));
  for (const letter of 'abcdefghijklmnopqrstuvwxy') assert.ok(ids.includes(letter), `fixture (${letter})`);
  assert.equal(new Set(ids).size, ids.length, 'fixture ids are unique');
  // (g) is the passing case of rule 3: an existing repo file:line.
  assert.equal(byId('g').rule, null);
  // Every rule 1 to 9 has at least one failing fixture.
  const rules = new Set(FIXTURES.filter((f) => f.rule !== null).map((f) => f.rule));
  assert.deepEqual([...rules].sort((a, b) => a - b), [1, 2, 3, 4, 5, 6, 7, 8, 9]);
  // Plan §7's rule per lettered fixture.
  const want = { a: 1, b: 1, c: 2, d: 3, e: 3, f: 3, h: 4, i: 4, j: 4, k: 4, l: 4, m: 5, n: 5, o: 6, p: 6, q: 6, r: 7,
    s: 7, t: 8, u: 8, v: 8, w: 9, x: 9, y: 9 };
  for (const [letter, rule] of Object.entries(want)) assert.equal(byId(letter).rule, rule, `fixture (${letter})`);
});

test('the fixture texts carry no URL literal (rule 5: built from fragments)', () => {
  const source = fs.readFileSync(SCRIPT, 'utf8') + fs.readFileSync(fileURLToPath(import.meta.url), 'utf8');
  assert.equal(/https?:\/\/[A-Za-z0-9]/.test(source.replace(/\/\/[^\n]*|\/\*[\s\S]*?\*\//g, '')), false);
});

for (const fixture of FIXTURES) {
  const label = fixture.id.length === 1 ? `(${fixture.id})` : fixture.id;
  test(`fixture ${label}: ${fixture.why}`, (t) => {
    const { resultsPath, hostingPath } = writeFixture(t, fixture);
    const errors = checkRecordFiles({ resultsPath, hostingPath, repoRoot: REAL_REPO });
    if (fixture.rule === null) {
      assert.deepEqual(errors, []);
      return;
    }
    assert.equal(errors.length, 1, `exactly one error, got ${JSON.stringify(errors)}`);
    assert.equal(errors[0].rule, fixture.rule);
    assert.ok(errors[0].message.includes(fixture.mentions),
      `message "${errors[0].message}" names "${fixture.mentions}"`);
  });
}

test('(f) names the missing file, and (g) passes only because the file exists under --repo', (t) => {
  const f = checkRecords({ ...fixtureTexts(byId('f')), repoRoot: REAL_REPO });
  assert.equal(f.length, 1);
  assert.match(f[0].message, /plugins\/nope\/missing\.cpp:12/);

  assert.ok(fs.existsSync(path.join(REAL_REPO, SDK_CITATION.replace(/:\d+$/, ''))));
  assert.deepEqual(checkRecords({ ...fixtureTexts(byId('g')), repoRoot: REAL_REPO }), []);
  const emptyRepo = tempDir(t, 'krate-demo-check-records-repo-');
  // The passing base cites the same file in another Option A cell, so every SDK citation fails here, all on rule 3.
  const g = checkRecords({ ...fixtureTexts(byId('g')), repoRoot: emptyRepo });
  assert.ok(g.length >= 1);
  assert.ok(g.every((e) => e.rule === 3 && e.message.includes(SDK_CITATION)), JSON.stringify(g));
  assert.ok(g.some((e) => e.message.includes('"Stability and maintainability"')), JSON.stringify(g));
});

test('parseResults reads the six fields, two-space continuation lines and the Environment sub-fields', () => {
  const text = [
    '# Krate Demo probe results', '', 'Intro paragraph.', '',
    '### P1-01 — Load',
    '- **Question:** R1',
    '- **Procedure:** node a.mjs',
    '- **Environment:** commit SHA: abc; module: x.vst3, 1 bytes,',
    '  mtime 2026-12-13; class ID: 00; plugin version: 1; Windows build: 26200; tools: node v24',
    '- **Records:** r.json',
    '- **Result:** 1',
    '  2',
    '- **Answer:** yes.',
    '',
    '### P1-02 — Pacing',
    '- **Question:** R1',
    '',
  ].join('\n');
  const { entries } = parseResults(text);
  assert.deepEqual([...entries.keys()], ['P1-01', 'P1-02']);
  const e = entries.get('P1-01');
  assert.equal(e.title, 'Load');
  assert.deepEqual([...e.fields.keys()], ['Question', 'Procedure', 'Environment', 'Records', 'Result', 'Answer']);
  assert.equal(e.fields.get('Result'), '1 2');
  assert.match(e.fields.get('Environment'), /module: x\.vst3, 1 bytes, mtime 2026-12-13; class ID: 00/);
  assert.deepEqual([...entries.get('P1-02').fields.keys()], ['Question']);
});

test('parseResults and parseHosting read the T004 layout of the real records', () => {
  const results = parseResults(fs.readFileSync(path.join(REAL_REPO, 'specs/krate-demo/probes/results.md'), 'utf8'));
  const ids = Array.from({ length: 25 }, (_, i) => `P1-${String(i + 1).padStart(2, '0')}`);
  assert.deepEqual([...results.entries.keys()], ids);
  for (const e of results.entries.values()) assert.equal(e.fields.size, 6, e.id);

  const hosting = parseHosting(fs.readFileSync(path.join(REAL_REPO, 'specs/krate-demo/decisions/hosting.md'), 'utf8'));
  assert.deepEqual(hosting.table.header,
    ['Criterion', 'Option A: dedicated host', 'Option B: REAPER', 'Option B: Carla']);
  assert.equal(hosting.table.rows.length, 12);
  for (const id of ['R1', 'R10', 'R14', 'R15', 'R26', 'R27', 'Q1', 'Q2', 'Q3', 'Q5', 'Q12', 'Q15']) {
    assert.ok(hosting.sections.has(id), id);
  }
  const q1 = hosting.sections.get('Q1').fields.get('Verdict');
  assert.ok(q1 === 'pending' || Q1_VERDICTS.includes(q1), q1);
});

test('parseArgs: defaults are the real records under the repo root; --repo moves them; bad args are refused', () => {
  const d = parseArgs([]);
  assert.equal(d.repoRoot, REAL_REPO);
  assert.equal(d.resultsPath, path.join(REAL_REPO, 'specs', 'krate-demo', 'probes', 'results.md'));
  assert.equal(d.hostingPath, path.join(REAL_REPO, 'specs', 'krate-demo', 'decisions', 'hosting.md'));
  assert.equal(d.selfTest, false);
  const r = parseArgs(['--repo', 'some/root', '--self-test']);
  assert.equal(r.repoRoot, path.resolve('some/root'));
  assert.equal(r.resultsPath, path.join(path.resolve('some/root'), 'specs', 'krate-demo', 'probes', 'results.md'));
  assert.equal(r.selfTest, true);
  const f = parseArgs(['--results', 'a.md', '--hosting', 'b.md']);
  assert.equal(f.resultsPath, path.resolve('a.md'));
  assert.equal(f.hostingPath, path.resolve('b.md'));
  assert.ok(parseArgs(['--bogus']).error);
  assert.ok(parseArgs(['--results']).error);
});

test('selfTest runs every fixture and reports no failure', () => {
  assert.deepEqual(selfTest({ repoRoot: REAL_REPO }), []);
});

test('CLI: the passing pair exits 0, a failing fixture exits 1 naming its rule, --self-test exits 0', (t) => {
  const pass = writeFixture(t, byId('pass'));
  const ok = runCli(['--results', pass.resultsPath, '--hosting', pass.hostingPath, '--repo', REAL_REPO]);
  assert.equal(ok.status, 0, ok.stdout + ok.stderr);
  assert.match(ok.stdout, /check-records: 0 error\(s\)/);

  const bad = writeFixture(t, byId('o'));
  const fail = runCli(['--results', bad.resultsPath, '--hosting', bad.hostingPath, '--repo', REAL_REPO]);
  assert.equal(fail.status, 1, fail.stdout + fail.stderr);
  assert.match(fail.stdout, /^rule 6: /m);
  assert.match(fail.stdout, /check-records: 1 error\(s\)/);

  const st = runCli(['--self-test']);
  assert.equal(st.status, 0, st.stdout + st.stderr);
  assert.match(st.stdout, new RegExp(`check-records self-test: ${FIXTURES.length}/${FIXTURES.length} ok`));
  assert.doesNotMatch(st.stderr, /Warning/);

  const missing = runCli(['--results', path.join(pass.dir, 'absent.md'), '--hosting', pass.hostingPath]);
  assert.equal(missing.status, 2);
  assert.equal(runCli(['--bogus']).status, 2);
});
