// Tests for null.mjs (specs/krate-demo-phase12 tasks.md T025; plan §10; the null form of spec SC-025).
// Run: node --test specs/krate-demo-phase12/evidence/null.test.mjs
// The takes are generated arrays; no file is read or written.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

import { nullOf, planComparisons } from './null.mjs';

const RATE = 48_000;
const FRAMES = 4800;
const db = (value) => 10 ** (value / 20);
const sine = (i, amplitude = 0.5) => amplitude * Math.sin((2 * Math.PI * 440 * i) / RATE);

// One take: `channels` are functions of the content frame. The content begins `lead` frames into the WAV; the frames
// around it hold loud noise that differs with `lead`, and must never count.
function take(channels, { lead = 100, wavStartSample = 0, frames = FRAMES, tail = 50 } = {}) {
  const total = lead + frames + tail;
  const samples = new Float32Array(total * channels.length);
  for (let i = 0; i < total; ++i) {
    const inside = i >= lead && i < lead + frames;
    channels.forEach((f, c) => { samples[i * channels.length + c] = inside ? f(i - lead) : ((i * lead) % 13) / 13; });
  }
  const contentStartSample = wavStartSample + lead;
  return {
    error: null,
    wav: { sampleRate: RATE, channels: channels.length, frames: total, samples },
    log: {
      take: { contentStartSample, wavStartSample, sampleRate: RATE },
      capture: { content: { startSample: contentStartSample, endSample: contentStartSample + frames } },
    },
  };
}

const scaled = (difference) => (i) => sine(i) * (1 + db(difference)); // differs from sine by `difference` dB
const near = (actual, expected) => assert.ok(Math.abs(actual - expected) < 0.1, `${actual} is not near ${expected}`);

test('equal takes: an exact null passes', () => {
  const r = nullOf(take([sine, sine]), take([sine, sine]));
  assert.equal(r.pass, true, r.reason);
  assert.equal(r.worstNullDb, null);
  assert.deepEqual(r.channels.map((c) => c.exactNull), [true, true]);
});

test('a -90 dB difference passes, a -70 dB difference fails', () => {
  const quiet = nullOf(take([sine, sine]), take([scaled(-90), scaled(-90)]));
  assert.equal(quiet.pass, true, quiet.reason);
  near(quiet.worstNullDb, -90);
  const loud = nullOf(take([sine, sine]), take([scaled(-70), scaled(-70)]));
  assert.equal(loud.pass, false);
  near(loud.worstNullDb, -70);
  assert.match(loud.reason, /-80 dB/);
});

test('the worst channel counts, whichever it is', () => {
  for (const channels of [[scaled(-90), scaled(-70)], [scaled(-70), sine]]) {
    const r = nullOf(take([sine, sine]), take(channels));
    assert.equal(r.pass, false);
    near(r.worstNullDb, -70);
  }
});

test('a channel of the reference below -60 dBFS fails, even when the takes are equal', () => {
  const at = (dbfs) => (i) => sine(i, Math.SQRT2 * db(dbfs)); // a sine's rms is its amplitude / sqrt(2)
  for (const quiet of [at(-61), () => 0]) {
    const r = nullOf(take([sine, quiet]), take([sine, quiet]));
    assert.equal(r.pass, false);
    assert.match(r.reason, /-60 dBFS/);
    assert.deepEqual(r.channels.map((c) => c.pass), [true, false]);
  }
  assert.equal(nullOf(take([at(-59)]), take([at(-59)])).pass, true);
});

test('the takes are aligned at contentStartSample, not at the start of their WAV', () => {
  const a = take([sine], { lead: 100, wavStartSample: 0 });
  const b = take([sine], { lead: 137, wavStartSample: 5000 });
  const r = nullOf(a, b);
  assert.equal(r.pass, true, r.reason);
  assert.deepEqual(r.alignment, { a: 100, b: 137 });
  // One sample off is no null.
  b.log.take.contentStartSample += 1;
  b.log.capture.content.startSample += 1;
  b.log.capture.content.endSample += 1;
  assert.equal(nullOf(a, b).pass, false);
});

test('the interval is the reference run\'s whole content: a difference in its last frame counts', () => {
  const click = (i) => (i === FRAMES - 1 ? 1 : sine(i));
  assert.equal(nullOf(take([sine]), take([click])).pass, false);
});

test('the other take may end later (FR-045), never earlier', () => {
  const longer = nullOf(take([sine]), take([(i) => (i < FRAMES ? sine(i) : 1)], { frames: FRAMES + 1000 }));
  assert.equal(longer.pass, true, longer.reason);
  assert.equal(longer.frames, FRAMES);
  const shorter = nullOf(take([sine]), take([sine], { frames: FRAMES - 1 }));
  assert.equal(shorter.pass, false);
  assert.match(shorter.reason, /shorter/);
});

test('takes that cannot be compared fail with their reason', () => {
  const good = take([sine]);
  const cases = [
    [{ ...good, error: 'WAV copy missing' }, /WAV copy missing/],
    [take([sine, sine]), /channel counts/],
    [{ ...good, wav: { ...good.wav, sampleRate: 44_100 } }, /sample rates/],
    [{ ...good, wav: { ...good.wav, frames: 200 } }, /outside the WAV/],
    [{ ...good, log: { ...good.log, take: null } }, /no take/],
    [{ ...good, log: { ...good.log, take: { ...good.log.take, wavStartSample: null } } }, /wavStartSample/],
    [{ ...good, log: { ...good.log, capture: null } }, /content/],
    [take([() => NaN]), /-80 dB/],
  ];
  for (const [b, reason] of cases) {
    const r = nullOf(good, b);
    assert.equal(r.pass, false);
    assert.match(r.reason, reason);
  }
  assert.equal(nullOf(take([() => NaN]), good).pass, false);
  assert.match(nullOf(take([sine], { frames: 0 }), good).reason, /empty/);
});

// ---- which takes are compared -----------------------------------------------------------------------------------------

const run = (project, group, ids = ['s1', 's2']) => (
  { label: `${project}-${group}`, project, group, segments: ids.map((segmentId) => ({ segmentId })) });
const both = (project) => [run(project, 'presentation'), run(project, 'plain')];

test('planComparisons: per project and segment, the run without presentation actions is the reference', () => {
  const { pairs, problems } = planComparisons([...both('profundum'), ...both('fixture')]);
  assert.deepEqual(problems, []);
  assert.deepEqual(pairs.map((p) => [p.sc, p.segmentId, p.a.run.label, p.b.run.label]), [
    ['SC-025', 's1', 'profundum-plain', 'profundum-presentation'],
    ['SC-025', 's2', 'profundum-plain', 'profundum-presentation'],
    ['SC-026', 's1', 'fixture-plain', 'fixture-presentation'],
    ['SC-026', 's2', 'fixture-plain', 'fixture-presentation'],
  ]);
});

test('planComparisons: a missing run, a second run, another segment list and an empty one are problems', () => {
  const assertProblem = (fixtureRuns, pattern) => {
    const { problems } = planComparisons([...both('profundum'), ...fixtureRuns]);
    assert.equal(problems.length, 1, problems.map((p) => p.text).join(' | '));
    assert.equal(problems[0].sc, 'SC-026');
    assert.match(problems[0].text, pattern);
  };
  assertProblem([run('fixture', 'plain')], /presentation.*found 0/);
  assertProblem([...both('fixture'), run('fixture', 'plain')], /plain.*found 2/);
  assertProblem([run('fixture', 'plain'), run('fixture', 'presentation', ['s1'])], /segments/);
  assertProblem([run('fixture', 'plain', []), run('fixture', 'presentation', [])], /no segment/);
});

test('null.mjs refuses an argument: exit 2, the last line says so', () => {
  const script = fileURLToPath(new URL('null.mjs', import.meta.url));
  const r = spawnSync(process.execPath, [script, '--unexpected'], { encoding: 'utf8' });
  assert.equal(r.status, 2);
  assert.match(r.stdout.trimEnd().split('\n').at(-1), /^null: refused: .*usage: node .*null\.mjs/);
});
