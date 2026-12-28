// Tests for check-acceptance.mjs (specs/krate-demo-phase16 tasks.md T034; spec FR-026, FR-027, SC-012).
// Run: node --test specs/krate-demo-phase16/evidence/check-acceptance.test.mjs
// A finished acceptance.md with every record it cites, planted in the OS temporary folder; each case breaks one thing.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { acceptanceProblems, main, ROW_IDS, seamsFor } from './check-acceptance.mjs';
import { abs, sha256File, writeJson } from './lane-common.mjs';
import { plantTrial } from './planted-trial.mjs';

const EVIDENCE = import.meta.dirname;
const TRIAL = 'trials/2026-12-25-alpha-phase16-1';
const B16 = 'records/lane-b16-alpha/result.json';
const V16 = 'records/lane-v16-alpha/record.json';
const A16 = 'records/lane-a16-alpha/result.json';
const U16 = 'records/lane-u16-alpha/record.json';
const NOTES = 'notes.md';
const VIDEO = 'a'.repeat(64);
const OTHER = 'b'.repeat(64);
const YES = Array(6).fill('yes');

const temporary = () => fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-acceptance-'));
const remove = (dir) => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });

// One planted set for the file; every case changes its own copy.
const master = temporary();
test.after(() => remove(master));
await plantTrial(path.join(master, 'trials'));
const demoSha256 = sha256File(path.join(master, TRIAL, 'rounds/1/demo.json'));
const common = { schemaVersion: 1, plugin: 'alpha', head: '0'.repeat(40), pass: true };
writeJson(path.join(master, B16), { ...common, lane: 'b16', binaries: {}, build: {}, warnings: {} });
writeJson(path.join(master, V16), { ...common, lane: 'v16', demoSha256, trialRecord: TRIAL, files: [] });
writeJson(path.join(master, A16), { ...common, lane: 'a16', demoSha256, verdict: 'passed', checks: [],
  video: { file: 'planted.mp4', bytes: 1, sha256: VIDEO }, frames: [], commands: [], trace: 'trace.json' });
writeJson(path.join(master, U16), { ...common, lane: 'u16', videoSha256: VIDEO, questions: YES.map((_, i) => `Question ${i + 1}?`),
  answers: YES, keptCopy: null });
fs.writeFileSync(path.join(master, NOTES), '# Notes\n');

const FULL = Object.fromEntries(ROW_IDS.map((id) => [id, [A16]]));
for (const id of ['S1', 'G1', 'G2', 'G4', 'G5', 'D1']) FULL[id] = [TRIAL];
Object.assign(FULL, { S2: [B16, A16], S8: [V16], S10: [U16, A16], G13: [A16, `${NOTES}#builds`] });

const link = (target) => `[record](${target})`;
const claimOf = (id) => (id === 'D1' ? 'Clause D1 (outside the application)' : `Claim ${id}`);
const rowOf = (id, cites) => `| ${id} | ${claimOf(id)} | ${cites.map(link).join(', ')} |`;
const markdown = (rows) => ['# Planted', '', '| ID | Claim | Evidence |', '|---|---|---|',
  ...Object.entries(rows).map(([id, cites]) => rowOf(id, cites)), ''].join('\n');

function plant(t) {
  const dir = temporary();
  t.after(() => remove(dir));
  fs.cpSync(master, dir, { recursive: true });
  return {
    dir,
    edit: (file, change) => {
      const value = JSON.parse(fs.readFileSync(path.join(dir, file), 'utf8'));
      writeJson(path.join(dir, file), { ...value, ...change });
    },
    problems: (rows = FULL, change = (text) => text) => acceptanceProblems(change(markdown(rows)), seamsFor(dir)),
  };
}

// Exactly one problem, and it says all of this.
function one(problems, ...parts) {
  assert.equal(problems.length, 1, problems.join('\n') || 'no problem');
  for (const part of parts) assert.ok(problems[0].includes(part), `"${problems[0]}" does not say "${part}"`);
}
const without = (id) => Object.fromEntries(Object.entries(FULL).filter(([name]) => name !== id));

// ---- the rows ---------------------------------------------------------------------------------------------------------

test('a full record', (t) => {
  const p = plant(t);
  assert.equal(ROW_IDS.length, 30);
  assert.deepEqual(p.problems(), []);
  const file = path.join(p.dir, 'acceptance.md');
  fs.writeFileSync(file, markdown(FULL).replaceAll('\n', '\r\n'));
  const lines = [];
  assert.equal(main([], { file, say: (line) => lines.push(line) }), 0);
  assert.equal(lines.at(-1), 'check-acceptance: PASS 30/30 rows (10 of 10 steps, 13 of 13 goals, 7 of 7 clauses)');
});

test('a missing row, an unknown row, a row that is there twice', (t) => {
  const p = plant(t);
  for (const id of ['S10', 'G7', 'D7']) one(p.problems(without(id)), id, 'missing');
  one(p.problems({ ...FULL, S11: [A16] }), 'S11', 'no such row');
  one(p.problems(FULL, (text) => `${text}${rowOf('S3', [A16])}\n`), 'S3', 'more than one row');
});

test('a row without a link, an open row, a row without a claim', (t) => {
  const p = plant(t);
  one(p.problems({ ...FULL, S3: [] }), 'S3', 'no link');
  one(p.problems({ ...FULL, S3: ['', '#the-steps'] }), 'S3', 'no link');
  one(p.problems(FULL, (text) => text.replace(rowOf('S3', [A16]), `| S3 | Claim S3 | ${A16} |`)), 'S3', 'no link');
  one(p.problems(FULL, (text) => text.replace(rowOf('S3', [A16]), '| S3 | Claim S3 | open |')), 'S3', 'open');
  one(p.problems(FULL, (text) => text.replace(rowOf('S3', [A16]), `| S3 | Claim S3 | open: ${link(A16)} |`)), 'S3', 'open');
  one(p.problems(FULL, (text) => text.replace('Claim S3', '')), 'S3', 'claim');
  one(p.problems(FULL, (text) => text.replace('Claim S3', 'a | b')), 'S3', 'three cells');
  one(p.problems(FULL, (text) => text.replace(claimOf('D1'), 'Clause D1')), 'D1', 'outside the application');
});

// ---- the cited files --------------------------------------------------------------------------------------------------

test('a cited file that is missing, or whose path is not relative', (t) => {
  const p = plant(t);
  one(p.problems({ ...FULL, S3: [A16, 'gone.md'], S4: [A16, 'gone.md'] }), 'gone.md', 'S3, S4', 'missing');
  for (const target of ['https://example.com/a.md', 'F:/tmp/a.md', '/tmp/a.md']) {
    one(p.problems({ ...FULL, S3: [A16, target] }), target, 'no relative path');
  }
  remove(path.join(p.dir, TRIAL));
  one(p.problems(), TRIAL, 'missing');
});

test('a record that did not pass', (t) => {
  for (const file of [B16, V16, A16]) {
    const p = plant(t);
    p.edit(file, { pass: false });
    one(p.problems(), file, 'did not pass');
  }
  const p = plant(t);
  p.edit(U16, { answers: null, pass: false });
  one(p.problems(), U16, 'answers');
});

test('another JSON record that says it did not pass', (t) => {
  const p = plant(t);
  const other = 'records/lane-x/result.json';
  const rows = { ...FULL, S9: [A16, other] };
  writeJson(path.join(p.dir, other), { pass: false });
  one(p.problems(rows), other, 'did not pass');
  writeJson(path.join(p.dir, other), { pass: true });
  assert.deepEqual(p.problems(rows), []);
  writeJson(path.join(p.dir, other), { entries: [] });
  assert.deepEqual(p.problems(rows), [], 'a JSON file that gives no verdict only has to exist');
});

test('the answers of the review', (t) => {
  const p = plant(t);
  p.edit(U16, { answers: YES.slice(1), pass: false });
  one(p.problems(), U16, 'six times "yes"');
  p.edit(U16, { answers: YES.with(2, 'no'), pass: false });
  one(p.problems(), U16, 'six times "yes"');
  p.edit(U16, { answers: YES, pass: false });
  one(p.problems(), U16, 'disagrees');
  p.edit(U16, { answers: YES.with(2, 'no'), pass: true });
  const both = p.problems();
  assert.equal(both.length, 2, both.join('\n'));
  assert.match(both.join('\n'), /six times "yes"[^]*disagrees/);
});

test('a record of another version, both versions named', (t) => {
  for (const file of [B16, V16]) {
    const p = plant(t);
    p.edit(file, { schemaVersion: 2 });
    one(p.problems(), file, 'schemaVersion 2', 'reads 1');
  }
});

test('a trial without a confirmation, and one of an earlier phase', (t) => {
  const p = plant(t);
  p.edit(`${TRIAL}/trial.json`, { confirmation: undefined });
  one(p.problems(), TRIAL, 'no confirmation');
  // Phase 8's trial records have no version. Cited in place of this phase's trial, one is refused.
  const q = plant(t);
  const old = 'trials/2026-12-18-alpha-phase8-1';
  writeJson(path.join(q.dir, old, 'trial.json'), { plugin: 'alpha' });
  const rows = Object.fromEntries(Object.entries(FULL).map(([id, cites]) => [id, cites.map((c) => (c === TRIAL ? old : c))]));
  one(q.problems(rows), old, 'schemaVersion (none)', 'reads 1');
});

// ---- the records together ---------------------------------------------------------------------------------------------

test('the records belong together: hashes', (t) => {
  for (const file of [V16, A16]) {
    const p = plant(t);
    p.edit(file, { demoSha256: OTHER });
    one(p.problems(), file, 'demo.json', OTHER, demoSha256);
  }
  const p = plant(t);
  p.edit(U16, { videoSha256: OTHER });
  one(p.problems(), U16, 'video', OTHER, VIDEO);
});

test('the records belong together: one plugin, one record per lane', (t) => {
  const p = plant(t);
  const beta = V16.replace('alpha', 'beta');
  fs.cpSync(path.join(p.dir, V16), path.join(p.dir, beta));
  p.edit(beta, { plugin: 'beta' });
  one(p.problems({ ...FULL, S8: [beta] }), 'alpha', 'beta');
  fs.cpSync(path.join(p.dir, A16), path.join(p.dir, 'old', A16));
  one(p.problems({ ...FULL, S9: [`old/${A16}`] }), 'A16', 'more than one');
});

test('the records belong together: every lane is cited', (t) => {
  const p = plant(t);
  const swapped = (from) => Object.fromEntries(Object.entries(FULL)
    .map(([id, cites]) => [id, cites.map((c) => (c === from ? NOTES : c))]));
  one(p.problems(swapped(V16)), 'V16', 'not cited');
  one(p.problems(swapped(A16)), 'A16', 'not cited');
  // These two also have rows that must cite them.
  for (const [target, lane, rows] of [[TRIAL, 'T16', 4], [U16, 'U16', 1]]) {
    const problems = p.problems(swapped(target));
    assert.equal(problems.length, rows + 1, problems.join('\n'));
    assert.ok(problems.some((problem) => problem.includes(lane) && problem.includes('not cited')), problems.join('\n'));
  }
});

test('fixed citations', (t) => {
  const p = plant(t);
  for (const id of ['G1', 'G2', 'G4', 'G5']) {
    one(p.problems({ ...FULL, [id]: [A16] }), id, 'T16');
    assert.deepEqual(p.problems({ ...FULL, [id]: [`${TRIAL}/record.md`] }), [], 'a file of the trial cites the trial');
  }
  one(p.problems({ ...FULL, S10: [A16], S9: [U16] }), 'S10', 'U16');
});

// ---- the committed file and the command -------------------------------------------------------------------------------

test('the committed frame', (t) => {
  // The main loop fills the evidence cells in after lane U16. Emptied again, the file is this frame at any time.
  const frame = fs.readFileSync(path.join(EVIDENCE, 'acceptance.md'), 'utf8')
    .replace(/^(\| [SGD]\d+ \| [^|]+ \|).*$/gm, '$1 open |');
  assert.deepEqual(acceptanceProblems(frame, seamsFor(EVIDENCE)), ROW_IDS.map((id) => `${id}: open`));
  const file = path.join(plant(t).dir, 'acceptance.md');
  fs.writeFileSync(file, frame);
  const lines = [];
  assert.equal(main([], { file, say: (line) => lines.push(line) }), 1);
  assert.equal(lines.length, 31);
  assert.equal(lines.at(-1), 'check-acceptance: FAIL 30 problems');
});

test('refusals: an argument, no acceptance.md', () => {
  const child = spawnSync(process.execPath, [path.join(EVIDENCE, 'check-acceptance.mjs'), 'extra'],
    { encoding: 'utf8', windowsHide: true });
  assert.equal(child.status, 2, child.stderr);
  assert.match(child.stdout, /^check-acceptance: refused: usage: /);
  const lines = [];
  assert.equal(main([], { file: path.join(master, 'none.md'), say: (line) => lines.push(line) }), 2);
  assert.match(lines.join('\n'), /^check-acceptance: refused: .*none\.md/);
});

test('no plugin name in the script, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(abs('plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a record of ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['check-acceptance.mjs', 'check-acceptance.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(path.join(EVIDENCE, file), 'utf8')), [], file);
  }
});
