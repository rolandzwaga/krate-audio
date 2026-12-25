// Tests for acceptance-frames.mjs (specs/krate-demo-phase16 tasks.md T026; plan section 3.12; spec SC-011, SC-015).
// Run: node --test specs/krate-demo-phase16/evidence/acceptance-frames.test.mjs
// Planted logs and timestamp lists only: no video, no process, no file is written.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';

import { framePair, judgementMarkdown, parseJudgement, verdictOf } from './acceptance-frames.mjs';

const PATH = '/segments/0/actions/3';
const SAMPLE_RATE = 48_000;
const samples = (ms) => ms * (SAMPLE_RATE / 1000);

// 60 frames per second as the application's probe reports them: rounded to the microsecond.
const TIMES = Array.from({ length: 300 }, (_, i) => Math.round((i * 1e6) / 60) / 1000);

const logOf = ({ startMs = 2005, preRollOffsetMs = 0 } = {}) => ({
  actions: [
    { path: '/segments/0/actions/2', started: { absoluteSample: samples(100) } },
    { path: PATH, started: { absoluteSample: samples(startMs) } },
  ],
  capture: { host: { sampleRate: SAMPLE_RATE }, configuration: { frameRate: 60 }, latency: { preRollOffsetMs } },
});
// startMs and endMs count from the segment's start; only their difference is the change's length.
const changeOf = (lengthMs = 0) => ({ actionPath: PATH, startMs: 700, endMs: 700 + lengthMs });

// ---- the frame pair -----------------------------------------------------------------------------------------------------

test('framePair: even frames at 60 per second', () => {
  assert.deepEqual(framePair(logOf(), changeOf(), TIMES),
    { beforeIndex: 119, beforeMs: 1983.333, afterIndex: 151, afterMs: 2516.667 });
  // A sweep: the frame after counts from its end.
  assert.deepEqual(framePair(logOf(), changeOf(400), TIMES),
    { beforeIndex: 119, beforeMs: 1983.333, afterIndex: 175, afterMs: 2916.667 });
});

test('framePair: a frame stamped just before the change is not taken, the one before it is', () => {
  assert.equal(TIMES[120], 2000);
  const pair = framePair(logOf({ startMs: 2000.5 }), changeOf(), TIMES);
  assert.deepEqual([pair.beforeIndex, pair.beforeMs], [119, 1983.333]);
});

test('framePair: a frame exactly 500 ms after the end is taken', () => {
  const pair = framePair(logOf({ startMs: 2000 }), changeOf(), TIMES);
  assert.deepEqual([pair.afterIndex, pair.afterMs], [150, 2500]);
});

test('framePair: timestamps that do not start at 0', () => {
  assert.deepEqual(framePair(logOf(), changeOf(), TIMES.slice(42)),
    { beforeIndex: 77, beforeMs: 1983.333, afterIndex: 109, afterMs: 2516.667 });
});

test('framePair: a gap elsewhere moves nothing', () => {
  const gap = TIMES.filter((_, i) => i < 30 || i >= 60);
  assert.deepEqual(framePair(logOf(), changeOf(), gap),
    { beforeIndex: 89, beforeMs: 1983.333, afterIndex: 121, afterMs: 2516.667 });
});

test('framePair: a pre-roll offset is added to the sample time', () => {
  assert.deepEqual(framePair(logOf({ preRollOffsetMs: 250 }), changeOf(), TIMES),
    { beforeIndex: 134, beforeMs: 2233.333, afterIndex: 166, afterMs: 2766.667 });
  assert.equal(framePair(logOf({ preRollOffsetMs: -250 }), changeOf(), TIMES).beforeMs, 1733.333);
});

test('framePair: a problem, never a guess', () => {
  const refused = (log, times, pattern) => {
    const pair = framePair(log, changeOf(), times);
    assert.deepEqual(Object.keys(pair), ['problem']);
    assert.match(pair.problem, pattern);
  };
  refused(logOf(), TIMES.slice(130), /no frame before the change/);
  refused(logOf(), [], /no frame before the change/);
  refused(logOf(), TIMES.filter((_, i) => i < 115 || i > 119), /frame 114 .* before the change/);
  refused(logOf(), TIMES.filter((_, i) => i < 150 || i > 160), /frame 150 .* after the change/);
  refused(logOf(), TIMES.slice(0, 140), /no frame .* after the change/);

  // The bars themselves: 100 ms ahead and 600 ms behind are allowed, a microsecond more is not.
  assert.deepEqual(framePair(logOf(), changeOf(), [1905, 2605]), { beforeIndex: 0, beforeMs: 1905, afterIndex: 1, afterMs: 2605 });
  refused(logOf(), [1904.999, 2605], /before the change/);
  refused(logOf(), [1905, 2605.001], /after the change/);
});

test('framePair: a log without the times gives a problem', () => {
  const broken = (edit) => {
    const log = logOf();
    edit(log);
    return framePair(log, changeOf(), TIMES).problem ?? '';
  };
  assert.match(broken((l) => { l.actions.pop(); }), /\/segments\/0\/actions\/3/);
  assert.match(broken((l) => { l.actions[1].started = null; }), /\/segments\/0\/actions\/3/);
  assert.match(broken((l) => { l.actions[1].started.absoluteSample = null; }), /\/segments\/0\/actions\/3/);
  assert.match(broken((l) => { l.capture = null; }), /capture record/);
  assert.match(broken((l) => { l.capture.latency = null; }), /capture record/);
});

// ---- judgement.md -------------------------------------------------------------------------------------------------------

const frame = (name, letter, index, ms, value) => ({ file: `frames/${name}.png`, sha256: letter.repeat(64), index, ms, value });
const PAIRS = [
  { parameterId: 'output.gain', segmentId: 'first',
    before: frame('1-before', 'a', 119, 1983.333, 0.5), after: frame('1-after', 'b', 151, 2516.667, 0.8) },
  { parameterId: 'output.bypass', segmentId: 'second',
    before: frame('2-before', 'c', 40, 666.667, 0), after: frame('2-after', 'd', 75, 1250, 1) },
];
const QUESTIONS = [
  'Does the control for this parameter show another value in the second frame?',
  'Is the editor free of any other window?',
];

// judgement.md with the given answers in the file's order.
function answered(...answers) {
  const rest = [...answers];
  return judgementMarkdown(PAIRS).replace(/^Answer:$/gm, () => `Answer: ${rest.shift() ?? ''}`);
}
const answersOf = (text) => parseJudgement(text).flatMap((s) => s.answers);

test('judgementMarkdown: a section per pair with files, hashes, parameter, values and both questions', () => {
  const [, ...sections] = judgementMarkdown(PAIRS).split(/^(?=## )/m);
  assert.equal(sections.length, PAIRS.length);
  sections.forEach((text, i) => {
    const { parameterId, segmentId, before, after } = PAIRS[i];
    for (const part of [parameterId, segmentId, before.file, before.sha256, after.file, after.sha256,
      `value ${before.value}`, `value ${after.value}`, ...QUESTIONS]) {
      assert.ok(text.includes(part), `section ${i + 1} lacks ${part}`);
    }
    assert.equal(text.match(/^Answer:$/gm).length, 2);
  });
});

test('judgement: a new file has every answer open', () => {
  assert.deepEqual(parseJudgement(judgementMarkdown(PAIRS)), PAIRS.map((p) => ({
    parameterId: p.parameterId, segmentId: p.segmentId, beforeSha256: p.before.sha256, afterSha256: p.after.sha256,
    answers: [null, null],
  })));
});

test('judgement: yes and no are read, everything else is open', () => {
  assert.deepEqual(answersOf(answered('yes', 'no', '  yes  ', 'no')), ['yes', 'no', 'yes', 'no']);
  assert.deepEqual(answersOf(answered('YES!', 'maybe', '', 'yes / no')), [null, null, null, null]);
  assert.deepEqual(answersOf(answered('yes', 'no', 'yes', 'yes').replaceAll('\n', '\r\n')), ['yes', 'no', 'yes', 'yes']);
});

test('judgement: an unknown or missing section is an error', () => {
  const text = answered('yes', 'yes', 'yes', 'yes');
  const [head, first, second] = text.split(/^(?=## )/m);
  assert.throws(() => parseJudgement(`${text}\n## Another section\n`), /unknown section "## Another section"/);
  assert.throws(() => parseJudgement(head + first), /pair/i);
  assert.throws(() => parseJudgement(head + second), /pair/i);
  assert.throws(() => parseJudgement(head + first + first), /pair/i);
  assert.throws(() => parseJudgement(head), /no section/);
  assert.throws(() => parseJudgement(''), /no section/);
});

test('judgement: a section without a hash, a question or its answer line is an error', () => {
  const text = answered('yes', 'yes', 'yes', 'yes');
  assert.throws(() => parseJudgement(text.replace(PAIRS[0].after.sha256, '')), /pair 1.*second frame/i);
  assert.throws(() => parseJudgement(text.replace(QUESTIONS[1], '')), /pair 1.*free of any other window/i);
  assert.throws(() => parseJudgement(text.replace('Answer: yes', '')), /pair 1.*another value/i);
});

// ---- the verdict --------------------------------------------------------------------------------------------------------

const recordOf = (...passes) => ({ checks: passes.map((pass, i) => ({ id: `s${i + 1}.x`, pass, detail: '' })), frames: PAIRS });
const verdict = (record, ...answers) => verdictOf(record, parseJudgement(answered(...answers)));

test('verdict: all checks passed and no answers', () => {
  assert.equal(verdictOf(recordOf(true, true), null), 'pending-judgement');
  assert.equal(verdict(recordOf(true, true)), 'pending-judgement');
});

test('verdict: every answer yes', () => {
  assert.equal(verdict(recordOf(true, true), 'yes', 'yes', 'yes', 'yes'), 'passed');
});

test('verdict: a no, a missing answer and a failed check do not pass', () => {
  assert.equal(verdict(recordOf(true, true), 'yes', 'yes', 'no', 'yes'), 'failed');
  assert.equal(verdict(recordOf(true, true), 'yes', 'yes', 'yes', ''), 'pending-judgement');
  assert.equal(verdict(recordOf(true, false), 'yes', 'yes', 'yes', 'yes'), 'failed');
  assert.equal(verdictOf(recordOf(true, false), null), 'failed');
  assert.equal(verdict(recordOf(), 'yes', 'yes', 'yes', 'yes'), 'failed'); // no check was made
  const unmade = { ...recordOf(true), checks: [{ id: 's1.x', detail: '' }] };
  assert.equal(verdict(unmade, 'yes', 'yes', 'yes', 'yes'), 'failed');
});

test('verdict: answers about other frames than the record\'s are no answers', () => {
  const record = recordOf(true);
  const yes = parseJudgement(answered('yes', 'yes', 'yes', 'yes'));
  const other = { ...PAIRS[1], after: { ...PAIRS[1].after, sha256: 'e'.repeat(64) } };
  assert.equal(verdictOf({ ...record, frames: [PAIRS[0], other] }, yes), 'pending-judgement');
  assert.equal(verdictOf({ ...record, frames: [PAIRS[0]] }, yes), 'pending-judgement');
  assert.equal(verdictOf(record, yes.slice(0, 1)), 'pending-judgement');
  assert.equal(verdictOf({ ...record, frames: [] }, []), 'pending-judgement');
});

// ---- names --------------------------------------------------------------------------------------------------------------

test('no plugin name in the module, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(new URL('../../../plugins/', import.meta.url), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a file for ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['acceptance-frames.mjs', 'acceptance-frames.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(new URL(file, import.meta.url), 'utf8')), [], file);
  }
});
