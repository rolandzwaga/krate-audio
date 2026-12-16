// Tests for check-records.mjs (specs/krate-demo-phase1 FR-072, SC-004, SC-026, SC-027; plan §3.8 and §7; task T028;
// specs/krate-demo-phase3 FR-076 to FR-078, SC-012, plan §3.12, task T140).
// The fixtures live in check-records.mjs (FIXTURES), so `--self-test` and this file run the same table. Each fixture is
// written to an fs.mkdtemp directory and checked through the file API and the CLI, as `--results`, `--hosting`,
// `--lanes`, `--ci`, `--repo`. Fixture URLs are built from fragments (tasks.md rule 5).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import {
  FIXTURES, fixtureTexts, checkRecords, checkRecordFiles, parseResults, parseHosting, parseArgs, selfTest, Q1_VERDICTS,
  ENTRY_IDS, CI_ROWS, parseLanes, parseCiJobs,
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
  const { resultsText, hostingText, lanesText, ciText } = fixtureTexts(fixture);
  const resultsPath = path.join(dir, 'results.md');
  const hostingPath = path.join(dir, 'hosting.md');
  const lanesPath = path.join(dir, 'lanes.md');
  const ciPath = path.join(dir, 'ci.yml');
  fs.writeFileSync(resultsPath, resultsText);
  fs.writeFileSync(hostingPath, hostingText);
  fs.writeFileSync(lanesPath, lanesText);
  fs.writeFileSync(ciPath, ciText);
  return { dir, resultsPath, hostingPath, lanesPath, ciPath };
}

const fileArgs = (w) => ['--results', w.resultsPath, '--hosting', w.hostingPath, '--lanes', w.lanesPath, '--ci', w.ciPath];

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
  // Every rule 1 to 9, and the P3 rules 10 to 12, has at least one failing fixture.
  const rules = new Set(FIXTURES.filter((f) => f.rule !== null).map((f) => f.rule));
  assert.deepEqual([...rules].sort((a, b) => a - b), [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12]);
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
    const { resultsPath, hostingPath, lanesPath, ciPath } = writeFixture(t, fixture);
    const accepted = [];
    const errors = checkRecordFiles({
      resultsPath, hostingPath, lanesPath, ciPath, repoRoot: REAL_REPO, final: Boolean(fixture.final), accepted,
    });
    if (fixture.rule === null) {
      assert.deepEqual(errors, []);
      assert.deepEqual(accepted.map((a) => `${a.id} ${a.field} ${a.value}`), fixture.accepts ?? []);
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
  const read = [...results.entries.keys()];
  // P1-01 .. P1-25 first, then the P3 entries written so far (P3-01 from T040; P3-02 .. P3-15 from T141), in order.
  assert.deepEqual(read.slice(0, 25), ids);
  const p3 = read.slice(25);
  assert.ok(p3.length >= 1 && p3[0] === 'P3-01', JSON.stringify(p3));
  assert.deepEqual(p3, ENTRY_IDS.filter((id) => p3.includes(id)));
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
  assert.equal(d.lanesPath, path.join(REAL_REPO, 'specs', 'krate-demo-phase3', 'evidence', 'lanes.md'));
  assert.equal(d.ciPath, path.join(REAL_REPO, '.github', 'workflows', 'ci.yml'));
  assert.equal(d.selfTest, false);
  assert.equal(d.final, false);
  const o = parseArgs(['--lanes', 'l.md', '--ci', 'c.yml', '--final']);
  assert.equal(o.lanesPath, path.resolve('l.md'));
  assert.equal(o.ciPath, path.resolve('c.yml'));
  assert.equal(o.final, true);
  assert.ok(parseArgs(['--lanes']).error);
  assert.ok(parseArgs(['--ci']).error);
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

// ---------------------------------------------------------------------------------------------------------------------
// Phase 3 (FR-076 to FR-078, plan §3.12, task T140)

test('FR-078: the eight self-test fixtures are in the table, each on its P3 rule', () => {
  const want = {
    'p3-valid': null, // a valid P3 entry
    'p3-missing-field': 10, // a missing field
    'p3-out-of-order': 12, // an out-of-order id
    'p3-lane-pending': null, // an accepted lane pending
    'p3-unknown-lane': 10, // an unknown lane name
    'p3-ci-non-ci-row': 10, // a CI pending on a non-CI row
    'p3-ci-unknown-job': 10, // a CI pending naming a job that is not in ci.yml (an invented name)
    'p3-final-rejects-pending': 10, // --final rejecting an otherwise accepted pending value
  };
  for (const [id, rule] of Object.entries(want)) assert.equal(byId(id).rule, rule, id);
  assert.deepEqual(byId('p3-lane-pending').accepts, ['P3-06 Result pending: lane T']);
  assert.equal(byId('p3-final-rejects-pending').final, true);
  // --final's fixture differs from the accepted lane pending only in the flag.
  const lane = fixtureTexts(byId('p3-lane-pending'));
  const fin = fixtureTexts(byId('p3-final-rejects-pending'));
  assert.equal(fin.resultsText, lane.resultsText);
  assert.equal(fin.lanesText, lane.lanesText);
  assert.equal(fin.ciText, lane.ciText);
});

test('ENTRY_IDS: P1-01 .. P1-25 then P3-01 .. P3-15; CI_ROWS is P3-12 Records and Result', () => {
  assert.equal(ENTRY_IDS.length, 40);
  assert.equal(ENTRY_IDS[0], 'P1-01');
  assert.equal(ENTRY_IDS[24], 'P1-25');
  assert.deepEqual(ENTRY_IDS.slice(25), Array.from({ length: 15 }, (_, i) => `P3-${String(i + 1).padStart(2, '0')}`));
  assert.deepEqual(CI_ROWS, { 'P3-12': ['Records', 'Result'] });
});

test('parseResults reads P3 headings with the P1 layout', () => {
  const text = ['### P3-07 — Profundum not supported', '- **Question:** FR-017', '- **Result:** pending: lane P',
    '### P2-01 — not a registered prefix', '- **Question:** x', ''].join('\n');
  const { entries } = parseResults(text);
  assert.deepEqual([...entries.keys()], ['P3-07']);
  assert.equal(entries.get('P3-07').title, 'Profundum not supported');
  assert.equal(entries.get('P3-07').fields.get('Result'), 'pending: lane P');
});

test('parseLanes reads the `## Lane <L>:` headings; parseCiJobs reads only the keys under `jobs:`', () => {
  const lanes = parseLanes(['# Lanes', '## Lane W: window', '## Lane T: timing', '### Lane P: not level 2',
    '## Lane CI: Windows CI', '## Order and stop rule', ''].join('\n'));
  assert.deepEqual([...lanes].sort(), ['CI', 'T', 'W']);

  const jobs = parseCiJobs(['name: CI', 'on:', '  push:', '  pull_request:', '# a comment at column 0', 'jobs:',
    '  build-windows:', '    runs-on: windows-2022', '    steps:', '      - name: x', '# another comment',
    '  test-windows:', 'env:', '  FOO: 1', ''].join('\n'));
  assert.deepEqual([...jobs].sort(), ['build-windows', 'test-windows']);

  const real = parseCiJobs(fs.readFileSync(path.join(REAL_REPO, '.github/workflows/ci.yml'), 'utf8'));
  for (const job of ['build-windows', 'test-windows']) assert.ok(real.has(job), job);
  for (const key of ['push', 'group', 'name']) assert.equal(real.has(key), false, key);
});

test('a CI pending naming a key outside `jobs:` (`push`, under `on:`) is rejected', () => {
  const errors = checkRecords({ ...fixtureTexts(byId('p3-ci-on-key')), repoRoot: REAL_REPO });
  assert.equal(errors.length, 1, JSON.stringify(errors));
  assert.equal(errors[0].rule, 10);
  assert.match(errors[0].message, /push/);
});

test('CLI: an accepted pending prints ACCEPTED-PENDING and exits 0; --final rejects it and exits 1', (t) => {
  const w = writeFixture(t, byId('p3-lane-pending'));
  const ok = runCli([...fileArgs(w), '--repo', REAL_REPO]);
  assert.equal(ok.status, 0, ok.stdout + ok.stderr);
  assert.match(ok.stdout, /^ACCEPTED-PENDING P3-06 Result pending: lane T$/m);
  assert.match(ok.stdout, /check-records: 0 error\(s\), 1 accepted pending/);

  const fin = runCli([...fileArgs(w), '--repo', REAL_REPO, '--final']);
  assert.equal(fin.status, 1, fin.stdout + fin.stderr);
  assert.doesNotMatch(fin.stdout, /ACCEPTED-PENDING/);
  assert.match(fin.stdout, /^rule 10: P3-06: \*\*Result:\*\* is pending/m);

  const ci = writeFixture(t, byId('p3-ci-pending'));
  const ciRun = runCli([...fileArgs(ci), '--repo', REAL_REPO]);
  assert.equal(ciRun.status, 0, ciRun.stdout + ciRun.stderr);
  assert.match(ciRun.stdout, /^ACCEPTED-PENDING P3-12 Records pending: CI presentation-windows$/m);
  assert.match(ciRun.stdout, /^ACCEPTED-PENDING P3-12 Result pending: CI build-windows$/m);

  const unknown = writeFixture(t, byId('p3-ci-unknown-job'));
  const bad = runCli([...fileArgs(unknown), '--repo', REAL_REPO]);
  assert.equal(bad.status, 1, bad.stdout + bad.stderr);
  assert.match(bad.stdout, /^rule 10: /m);

  const missingLanes = runCli([...fileArgs(w).slice(0, 4), '--lanes', path.join(w.dir, 'absent.md'), '--ci', w.ciPath]);
  assert.equal(missingLanes.status, 2);
});
