// Tests for trial-record.mjs (specs/krate-demo-phase16 tasks.md T024; plan section 3.10; spec SC-010 and SC-021).
// Run: node --test specs/krate-demo-phase16/evidence/trial-record.test.mjs
// Planted records in a temporary folder. Starts node only (the application's `validate` on the fixture's project).
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test, { after } from 'node:test';

import { demoLacking, fillRecord, invalidDemo, plantedDemo, plantTrial } from './planted-trial.mjs';
import { checkRecord, confirmationProblem, readTrial, recordMarkdown, settle } from './trial-record.mjs';
import { incompleteSentence, PASTE_SENTENCE } from './trial-rules.mjs';

const ROOT = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-trial-record-'));
after(() => fs.rmSync(ROOT, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
const tempDir = () => fs.mkdtempSync(path.join(ROOT, 'case-'));

const INVALID = { demo: invalidDemo() };
const INCOMPLETE = { demo: demoLacking(3, 5) };
const COMPLETE = { demo: plantedDemo() };
const FEEDBACK = 'Bitte langsamer: "slower", please.\r\n';

// One finished record with every kind of round and message; each case changes its own copy.
const FULL = await plantTrial(tempDir(), {
  rounds: [{ ...INVALID, withSentence: true }, INCOMPLETE, { ...COMPLETE, feedback: FEEDBACK },
    { demo: plantedDemo((d) => { d.title = 'A slower one'; }) }],
});
const copyOf = (dir) => {
  const copy = path.join(tempDir(), path.basename(dir));
  fs.cpSync(dir, copy, { recursive: true });
  return copy;
};

const read = (dir, name) => fs.readFileSync(path.join(dir, name), 'utf8');
const readJson = (dir, name) => JSON.parse(read(dir, name));
const write = (dir, name, value) => fs.writeFileSync(path.join(dir, name),
  typeof value === 'string' ? value : `${JSON.stringify(value, null, 2)}\n`);
const change = (dir, name, members) => write(dir, name, { ...readJson(dir, name), ...members });
const replace = (dir, name, from, to) => {
  const text = read(dir, name);
  assert.ok(text.includes(from), `${name} holds "${from}"`);
  write(dir, name, text.replace(from, () => to));
};
const sha256 = (text) => crypto.createHash('sha256').update(text).digest('hex');
const filesOf = (dir) => Object.fromEntries(fs.readdirSync(dir, { recursive: true, withFileTypes: true }).filter((e) => e.isFile())
  .map((e) => path.join(e.parentPath, e.name)).sort().map((file) => [path.relative(dir, file), fs.readFileSync(file, 'latin1')]));

// Changes a copy of the full record and wants every pattern matched by a problem, and no problem without one.
function finds(name, edit, ...patterns) {
  const dir = copyOf(FULL);
  edit(dir);
  const problems = checkRecord(dir);
  for (const pattern of patterns) assert.ok(problems.some((p) => pattern.test(p)), `${name}: ${pattern} in ${JSON.stringify(problems)}`);
  assert.deepEqual(problems.filter((p) => !patterns.some((pattern) => pattern.test(p))), [], name);
}

test('a full record has no problem, and its project is gone', () => {
  assert.deepEqual(fs.readdirSync(path.dirname(FULL)), [path.basename(FULL)], 'no scratch folder is left');
  const before = filesOf(FULL);
  assert.deepEqual(checkRecord(FULL), []);
  assert.deepEqual(filesOf(FULL), before, 'the check writes nothing');
  assert.equal(confirmationProblem(FULL), null);
  assert.equal(readTrial(FULL).plugin, 'alpha');
  assert.deepEqual(checkRecord(copyOf(FULL)), [], 'nor in another place');

  assert.deepEqual(readTrial(FULL).rounds.map((r) => [r.errors > 0, r.polish]), [[true, false], [false, false], [false, false], [false, true]]);
  const rounds = [1, 2, 3, 4].map((n) => readJson(FULL, `rounds/${n}/round.json`));
  assert.deepEqual(rounds.map((r) => r.missing), [[], [3, 5], [], []]);
  assert.deepEqual(rounds.map((r) => r.feedback), [false, false, true, false]);
  assert.equal(read(FULL, 'rounds/2/message.txt'), `${incompleteSentence([3, 5])}\n`);
  assert.ok(read(FULL, 'rounds/1/message.txt').endsWith(`\n${PASTE_SENTENCE}\n`));
});

test('the bar: the count sequences as whole records', async () => {
  const problemsOf = async (rounds) => {
    const dir = await plantTrial(tempDir(), { rounds });
    return { dir, problems: checkRecord(dir) };
  };
  const times = (n, round) => Array.from({ length: n }, () => round);

  const six = await problemsOf([...times(5, INVALID), COMPLETE]);
  assert.deepEqual(six.problems, [], 'complete in round 6');
  assert.match(read(six.dir, 'record.md'), /^Paste-backs: 5$/m);

  const late = ['the first complete round is round 7: the trial misses the bar (round 6)'];
  assert.deepEqual((await problemsOf([...times(6, INVALID), COMPLETE])).problems, late, 'complete in round 7');
  for (const valid of [1, 2, 3]) {
    const { problems } = await problemsOf([...times(valid - 1, INVALID), ...times(7 - valid, INCOMPLETE), COMPLETE]);
    assert.deepEqual(problems, late, `valid in round ${valid}, complete in round 7`);
  }

  const five = await problemsOf([INVALID, INVALID, INCOMPLETE, INCOMPLETE, COMPLETE]);
  assert.deepEqual(five.problems, [], 'valid in round 3, complete in round 5');
  assert.match(read(five.dir, 'record.md'), /^Paste-backs: 4$/m);
  assert.deepEqual(readTrial(five.dir).rounds.map((r) => r.polish), [false, false, false, false, false]);

  const feedback = { ...COMPLETE, feedback: FEEDBACK };
  assert.deepEqual((await problemsOf([feedback, INCOMPLETE])).problems, ['the last round (2) is not complete']);
  assert.deepEqual((await problemsOf([feedback, INVALID])).problems, ['the last round (2) is not complete']);
  assert.deepEqual((await problemsOf([INCOMPLETE])).problems,
    ['no round is complete: the trial misses the bar (round 6)', 'the last round (1) is not complete']);
});

test('messages: what may have been sent back after each kind of round', () => {
  finds('the sentence with another item', (d) => write(d, 'rounds/2/message.txt', `${incompleteSentence([3])}\n`), /^round 2: message\.txt/);
  finds('the sentence with one item more', (d) => write(d, 'rounds/2/message.txt', `${incompleteSentence([3, 4, 5])}\n`), /^round 2: message\.txt/);
  finds('free text without the marker', (d) => change(d, 'rounds/3/round.json', { feedback: false }), /^round 3: message\.txt .*marker/, /^record\.md: the measured part/);
  finds('free text after an incomplete round', (d) => write(d, 'rounds/2/message.txt', FEEDBACK), /^round 2: message\.txt/);
  for (const n of [1, 2]) {
    finds(`a marker before the bar round, round ${n}`, (d) => {
      change(d, `rounds/${n}/round.json`, { feedback: true });
      write(d, `rounds/${n}/message.txt`, FEEDBACK);
    }, new RegExp(`^round ${n}: .*feedback marker`), /^record\.md: the measured part/);
  }
  finds('free text added to a report', (d) => write(d, 'rounds/1/message.txt', `${read(d, 'rounds/1/message.txt')}Use the gain.\n`), /^round 1: message\.txt/);
  finds('a report without the fixed sentence', (d) => write(d, 'rounds/1/message.txt', read(d, 'rounds/1/report.txt')));
  finds('empty feedback', (d) => write(d, 'rounds/3/message.txt', ' \n'), /^round 3: message\.txt/);
  for (const n of [1, 2, 3]) finds(`no message in round ${n}`, (d) => fs.rmSync(path.join(d, `rounds/${n}/message.txt`)), new RegExp(`^round ${n}: message\\.txt missing`));
  finds('feedback without a reply', (d) => {
    write(d, 'rounds/4/message.txt', FEEDBACK);
    change(d, 'rounds/4/round.json', { feedback: true });
  }, /^round 4: .*no round after it/, /^record\.md: the measured part/);
});

test('an edited reply, and a demo.json that is not its block', () => {
  finds('an edited reply', (d) => replace(d, 'rounds/2/reply.txt', 'That is all.', 'That is it.'), /^round 2: reply\.txt SHA-256/);

  finds('the marker of a saved file on a reply with a block', (d) => change(d, 'rounds/2/round.json', { savedFile: true }),
    /^round 2: round\.json says savedFile, and reply\.txt holds 1 json blocks/);

  // The file changed together with its recorded hash and its report: only the reply still tells.
  finds('demo.json is not the reply\'s block', (d) => {
    const demo = read(d, 'rounds/4/demo.json').replace('A slower one', 'Another title');
    const old = readJson(d, 'rounds/4/round.json').demoSha256;
    write(d, 'rounds/4/demo.json', demo);
    change(d, 'rounds/4/round.json', { demoSha256: sha256(demo) });
    const bytes = { from: read(FULL, 'rounds/4/demo.json').length, to: demo.length };
    const report = readJson(d, 'rounds/4/validation-report.json');
    write(d, 'rounds/4/validation-report.json', { ...report, demoFile: { sha256: sha256(demo), bytes: bytes.to } });
    replace(d, 'rounds/4/report.txt', `${old} (${bytes.from} bytes)`, `${sha256(demo)} (${bytes.to} bytes)`);
    change(d, 'trial.json', { confirmation: { demoSha256: sha256(demo), at: '2026-12-25T12:05:00.000Z' } });
  }, /^round 4: demo\.json is not the json block of reply\.txt/);
});

test('the rounds: hashes, reports, counts and markers', () => {
  finds('an edited demo.json', (d) => replace(d, 'rounds/2/demo.json', '"title"', ' "title"'),
    /^round 2: demo\.json SHA-256/, /^round 2: demo\.json is not the json block/, /^round 2: validation-report\.json judges another demo\.json/);
  finds('an edited report', (d) => replace(d, 'rounds/1/report.txt', 'output.invented', 'output.gain'), /^round 1: report\.txt/, /^round 1: message\.txt/);
  finds('a report of another snapshot', (d) => {
    const report = readJson(d, 'rounds/2/validation-report.json');
    write(d, 'rounds/2/validation-report.json', { ...report, snapshot: { ...report.snapshot, sha256: 'a1'.repeat(32) } });
  }, /^round 2: validation-report\.json judges another snapshot/, /^round 2: report\.txt/);
  finds('a round made valid by hand', (d) => {
    const report = { ...readJson(d, 'rounds/1/validation-report.json'), valid: true, findings: [] };
    write(d, 'rounds/1/validation-report.json', report);
    change(d, 'rounds/1/round.json', { errors: 0, errorRuleIds: [], inventedIds: 0 });
  }, /^round 1: demo\.json has errors/, /^round 1: report\.txt/, /^record\.md: the measured part/);
  finds('a wrong count', (d) => change(d, 'rounds/1/round.json', { warnings: 9 }), /^round 1: round\.json warnings 9/);
  finds('wrong missing points', (d) => change(d, 'rounds/2/round.json', { missing: [3] }), /^round 2: round\.json missing \[3\]/);
  finds('no missing points', (d) => change(d, 'rounds/2/round.json', { missing: undefined }), /^round 2: round\.json missing/);
  finds('a polish round without its marker', (d) => change(d, 'rounds/4/round.json', { polish: false }), /^round 4: round\.json polish false/);
  finds('a counted round marked as polish', (d) => change(d, 'rounds/2/round.json', { polish: true }), /^round 2: round\.json polish true/);
  finds('no feedback member', (d) => change(d, 'rounds/2/round.json', { feedback: undefined }), /^round 2: round\.json feedback/);
  finds('other rounds in trial.json', (d) => change(d, 'trial.json', { rounds: readTrial(d).rounds.slice(1) }), /^trial\.json rounds/);
  finds('a missing round', (d) => fs.rmSync(path.join(d, 'rounds/2'), { recursive: true }), /^rounds\/ is not 1 to 3/);
  finds('a missing report', (d) => fs.rmSync(path.join(d, 'rounds/2/report.txt')), /^round 2: report\.txt missing/);
  finds('no round', (d) => fs.rmSync(path.join(d, 'rounds'), { recursive: true }), /^no round is stored/);
  finds('something else among the rounds', (d) => write(d, 'rounds/notes.txt', 'x'), /^rounds\/notes\.txt is no round/);
  finds('a round.json that is no JSON', (d) => write(d, 'rounds/2/round.json', '{'), /round\.json/);
});

test('what the model was given: the pack, the manual and the request', () => {
  finds('another manual', (d) => write(d, 'manual.html', '<p>'), /^manual\.html SHA-256/);
  finds('a changed listing', (d) => replace(d, 'pack-listing.txt', 'total files=1', 'total files=2'), /^pack-listing\.txt SHA-256/, /^record\.md: the measured part/);
  finds('a changed pack', (d) => replace(d, 'fixture-authoring-pack/catalog.json', '"Gain"', '"Volume"'), /^fixture-authoring-pack\/catalog\.json/);
  finds('a file added to the pack', (d) => write(d, 'fixture-authoring-pack/hint.md', 'x'), /^fixture-authoring-pack\/hint\.md/);
  finds('a missing pack file', (d) => fs.rmSync(path.join(d, 'fixture-authoring-pack/catalog.json')), /^fixture-authoring-pack\/catalog\.json/);
  finds('a changed request', (d) => replace(d, 'request.md', '- A MIDI phrase.', '- A MIDI chord.'), /^request\.md: /);
  finds('a request that names an entry', (d) => replace(d, 'request.md', 'Tone:', 'Tone: loud, with output.gain'), /^request\.md: .*output\.gain/);
  finds('another manual address', (d) => change(d, 'trial.json', { manualUrl: 'https://example.com/other.html' }), /^request\.md: /, /^record\.md: the measured part/);
  for (const name of ['manual.html', 'request.md', 'pack-listing.txt', 'plugin-metadata.json', 'plugin-build.json', 'run-configuration.json']) {
    finds(`no ${name}`, (d) => fs.rmSync(path.join(d, name)), new RegExp(`^${name.replace('.', '\\.')} missing$`));
  }
});

test('the run configuration of the record is used', () => {
  const other = (d) => {
    const configuration = readJson(d, 'run-configuration.json');
    write(d, 'run-configuration.json', { ...configuration, process: { ...configuration.process, sampleRate: 96000 } });
  };
  const judged = [1, 2, 3, 4].map((n) => new RegExp(`^round ${n}: validation-report\\.json judges under another run configuration`));
  finds('a changed one', other, /^run-configuration\.json SHA-256/, ...judged);
  finds('a changed one with its hash', (d) => {
    other(d);
    change(d, 'trial.json', { runConfigurationSha256: sha256(read(d, 'run-configuration.json')) });
  }, ...judged, /^record\.md: the measured part/);
});

test('required fields of record.md', () => {
  const field = (fields, ...patterns) => finds(JSON.stringify(fields), (d) => fillRecord(d, fields), ...patterns);
  field({ Model: '' }, /^record\.md: "Model:" is empty/);
  field({ 'How the pack was supplied': ' ' }, /^record\.md: "How the pack was supplied:" is empty/);
  field({ 'How the manual was supplied': 'in sections' }, /^record\.md: "How the manual was supplied:" must read whole/);
  field({ 'How the manual was supplied': '' }, /^record\.md: "How the manual was supplied:" must read whole/);
  field({ 'Format reminders sent': 'two' }, /^record\.md: "Format reminders sent:" must be a number/);
  field({ 'Format reminders sent': '2' });
  finds('a round not attested', (d) => replace(d, 'record.md', "Round 2 file is the LLM's output, unedited: yes", "Round 2 file is the LLM's output, unedited:"),
    /^record\.md: "Round 2 file is the LLM's output, unedited:" must read yes/);
  finds('a field line removed', (d) => replace(d, 'record.md', 'Model: Example model 1\n', ''), /^record\.md: "Model:" is missing/);

  const lessons = (lines, ...patterns) => finds(JSON.stringify(lines), (d) => fillRecord(d, {}, lines), ...patterns);
  lessons(['- Lesson: the hints were thin | Resolution: abc1234 apps/krate-demo/authoring/AUTHORING.md',
    '- Lesson: one more | Resolution: no change: the rule is there already']);
  lessons(['- Lesson: the hints were thin'], /^record\.md: lesson "- Lesson: the hints were thin" has no resolution/);
  lessons(['- Lesson: the hints were thin | Resolution: '], /^record\.md: lesson .* has no resolution/);
  lessons(['- Lesson: the hints were thin | Resolution: no change:'], /^record\.md: lesson .* has no resolution/);
  lessons(['- Lesson: the hints were thin | Resolution: abc1234'], /^record\.md: lesson .* has no resolution/);
  lessons(['- none', '- Lesson: the hints were thin'], /^record\.md: lesson "- none"/, /^record\.md: lesson "- Lesson/);
  lessons(['The hints were thin.'], /^record\.md: lesson "The hints were thin\."/);
  lessons([], /^record\.md: no lesson/);

  finds('an edited measured part', (d) => replace(d, 'record.md', 'Paste-backs: 2', 'Paste-backs: 1'), /^record\.md: the measured part/);
  finds('saved with CRLF', (d) => write(d, 'record.md', read(d, 'record.md').replaceAll('\n', '\r\n')));
  finds('no record.md', (d) => fs.rmSync(path.join(d, 'record.md')), /^the trial is not finished/);
  finds('no finished state', (d) => change(d, 'trial.json', { finishedAt: undefined }), /^the trial is not finished/);
});

test('recordMarkdown: the measured part, and the fields that were filled in before', () => {
  const dir = copyOf(FULL);
  const text = recordMarkdown(dir);
  for (const line of ['First complete round: 3', 'Paste-backs: 2', 'Meets the bar (at most five paste-backs): yes', 'Polish rounds: 4',
    '| Video type / demoType | short_feature_walkthrough | short_feature_walkthrough |',
    '| Approximate duration / targetDurationMs | about 8 seconds | 7500 |']) {
    assert.ok(text.split('\n').includes(line), line);
  }
  assert.equal(text, read(dir, 'record.md'), 'written again, nothing the user filled in is lost');
  fs.rmSync(path.join(dir, 'record.md'));
  const empty = recordMarkdown(dir);
  assert.match(empty, /^Model:$/m);
  assert.match(empty, /^Round 4 file is the LLM's output, unedited:$/m);
  assert.ok(!empty.includes('- none\n'));
});

test('the confirmation: none, and one for another demo.json', () => {
  const none = /^no confirmation of the last round/;
  const another = /^the confirmation is for another demo\.json than round 4's/;
  for (const [members, pattern] of [
    [{ confirmation: undefined }, none],
    [{ confirmation: null }, none],
    [{ confirmation: { demoSha256: readJson(FULL, 'rounds/3/round.json').demoSha256, at: '2026-12-25T12:05:00.000Z' } }, another],
    [{ confirmation: { ...readTrial(FULL).confirmation, at: '' } }, /^the confirmation has no time/],
  ]) {
    const dir = copyOf(FULL);
    change(dir, 'trial.json', members);
    assert.match(confirmationProblem(dir), pattern);
    assert.deepEqual(checkRecord(dir), [confirmationProblem(dir)]);
  }
  const dir = copyOf(FULL);
  fs.rmSync(path.join(dir, 'rounds'), { recursive: true });
  assert.match(confirmationProblem(dir), /^no round is stored/);
});

test('versions: another or a missing one is refused by every reader, both named', () => {
  for (const [schemaVersion, found] of [[undefined, '(none)'], [2, '2']]) {
    const dir = copyOf(FULL);
    change(dir, 'trial.json', { schemaVersion });
    const before = filesOf(dir);
    const wanted = `schemaVersion ${found}, this script reads 1`;
    const refused = (err) => err.message.includes('trial.json') && err.message.endsWith(wanted);
    assert.throws(() => settle(dir), refused);
    assert.throws(() => readTrial(dir), refused);
    assert.throws(() => recordMarkdown(dir), refused);
    const problems = checkRecord(dir);
    assert.equal(problems.length, 1);
    assert.ok(problems[0].endsWith(wanted), problems[0]);
    assert.equal(confirmationProblem(dir), problems[0]);
    assert.deepEqual(filesOf(dir), before);
  }
  assert.match(confirmationProblem(path.join(ROOT, 'no-such-record')), /trial\.json/);
  assert.equal(checkRecord(path.join(ROOT, 'no-such-record')).length, 1);
});

test('settle: the same bytes when it runs again', () => {
  const dir = copyOf(FULL);
  const before = filesOf(dir);
  settle(dir);
  settle(dir);
  assert.deepEqual(filesOf(dir), before);
  assert.equal(read(dir, 'rounds/3/message.txt'), FEEDBACK);
});

test('settle: puts right what an interrupted command left', async () => {
  const wanted = await plantTrial(tempDir(), { rounds: [{ ...COMPLETE, feedback: FEEDBACK }, INCOMPLETE], finished: false });
  const after2 = filesOf(wanted);
  const settled = (name, edit) => {
    const dir = copyOf(wanted);
    edit(dir);
    assert.notDeepEqual(filesOf(dir), after2, `${name}: the case changes something`);
    settle(dir);
    assert.deepEqual(filesOf(dir), after2, name);
  };
  // What runRound alone leaves: its own polish value, no missing points, no marker and no message.
  settled('stopped before settle', (d) => {
    change(d, 'rounds/2/round.json', { missing: undefined, feedback: undefined });
    fs.rmSync(path.join(d, 'rounds/2/message.txt'));
  });
  settled('stopped before trial.json', (d) => change(d, 'trial.json', { rounds: readTrial(d).rounds.slice(0, 1) }));
  settled('stopped before message.txt', (d) => fs.rmSync(path.join(d, 'rounds/2/message.txt')));
  settled('stopped inside message.txt', (d) => write(d, 'rounds/2/message.txt', 'The file is valid, but'));
  settled('wrong polish values', (d) => {
    change(d, 'rounds/1/round.json', { polish: true });
    change(d, 'rounds/2/round.json', { polish: false });
  });
  settled('wrong missing points', (d) => change(d, 'rounds/2/round.json', { missing: [1] }));
  settled('stopped before a round was in place', (d) => {
    fs.mkdirSync(path.join(d, 'rounds/.3.partial'));
    write(d, 'rounds/.3.partial/reply.txt', 'half');
  });

  // Phase 8 marks every round after the first valid one as polish; before the first complete one none is.
  const incomplete = await plantTrial(tempDir(), { rounds: [INCOMPLETE, INCOMPLETE], finished: false });
  assert.deepEqual([1, 2].map((n) => readJson(incomplete, `rounds/${n}/round.json`).polish), [false, false]);
  assert.deepEqual(readTrial(incomplete).rounds, [1, 2].map((round) => ({ round, errors: 0, polish: false })));

  // A feedback that stopped before its marker is taken back; an edited message of an earlier round is left to the check.
  const complete = await plantTrial(tempDir(), { rounds: [COMPLETE], finished: false });
  write(complete, 'rounds/1/message.txt', FEEDBACK);
  settle(complete);
  assert.ok(!fs.existsSync(path.join(complete, 'rounds/1/message.txt')));
  const edited = copyOf(FULL);
  write(edited, 'rounds/2/message.txt', FEEDBACK);
  settle(edited);
  assert.equal(read(edited, 'rounds/2/message.txt'), FEEDBACK);
});

test('no plugin name in the modules, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(new URL('../../../plugins/', import.meta.url), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a file for ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['trial-record.mjs', 'planted-trial.mjs', 'trial-record.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(new URL(file, import.meta.url), 'utf8')), [], file);
  }
});
