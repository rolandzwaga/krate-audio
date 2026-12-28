// Tests for probe-driver.mjs: RpcClient, validateSteps, compileSchedule, selectVariant and runSteps against a fake
// spike on a pair of PassThrough streams (specs/krate-demo-phase1, T023; SC-031). launchSpike needs the exe and is run
// by T040's smoke, not here.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { PassThrough } from 'node:stream';

import {
  KNOWN_METHODS,
  ProbeVersionError,
  RpcError,
  TimeoutError,
  RpcClient,
  validateSteps,
  compileSchedule,
  selectVariant,
  runSteps,
  makeSpikeKiller,
} from './probe-driver.mjs';

// A scripted fake spike: answers each request line with {"jsonrpc":"2.0","probe":<probe>,"id":...,"result":...} and
// records every request it read. `results[method]` is a value or a function (params, calls) -> value; a method in
// `silent` is never answered.
function makeFake({ results = {}, silent = [], probe = 1, clientOptions = {} } = {}) {
  const toSpike = new PassThrough();
  const fromSpike = new PassThrough();
  const calls = [];
  let pending = '';
  toSpike.setEncoding('utf8');
  toSpike.on('data', (chunk) => {
    pending += chunk;
    let nl;
    while ((nl = pending.indexOf('\n')) >= 0) {
      const line = pending.slice(0, nl);
      pending = pending.slice(nl + 1);
      const msg = JSON.parse(line);
      calls.push(msg);
      if (silent.includes(msg.method)) continue;
      const r = results[msg.method];
      const result = typeof r === 'function' ? r(msg.params, calls) : (r ?? {});
      fromSpike.write(`${JSON.stringify({ jsonrpc: '2.0', probe, id: msg.id, result })}\n`);
    }
  });
  const client = new RpcClient(fromSpike, toSpike, clientOptions);
  return { client, calls, toSpike, fromSpike, methods: () => calls.map((c) => c.method) };
}

const tick = () => new Promise((resolve) => setTimeout(resolve, 20));

const base = (steps, extra = {}) => ({
  probe: 1,
  module: 'build/windows-x64-release/VST3/Release/Fixture.vst3',
  plugin: 'Fixture',
  mode: 'headless',
  ...extra,
  steps,
});

test('KNOWN_METHODS is the 26 methods of plan 3.3 and the four of Phase 3 plan 3.6', () => {
  assert.equal(KNOWN_METHODS.length, 30);
  assert.equal(new Set(KNOWN_METHODS).size, 30);
  for (const m of ['load', 'upload_schedule', 'clock_sync', 'echo_ui', 'simulate_crash', 'stop']) {
    assert.ok(KNOWN_METHODS.includes(m), m);
  }
  for (const m of ['presentation_supported', 'presentation_call', 'popup_close_timer', 'hold_ui']) {
    assert.ok(KNOWN_METHODS.includes(m), m);
  }
  assert.ok(Object.isFrozen(KNOWN_METHODS));
});

test('three untimed + two timed: three live calls in order, then one upload_schedule', async () => {
  const fake = makeFake({ results: { upload_schedule: (p) => ({ baseSample: 30000, count: p.entries.length }) } });
  const file = base([
    { call: 'load', params: { sampleRate: 48000, blockSize: 256 } },
    { call: 'process_start', params: { wavPath: 'F:/tmp/x.wav' } },
    { call: 'get_parameter', params: { id: 100 } },
    {
      schedule: {
        startDelaySamples: 25600,
        entries: [
          { offset: 0, op: 'note_on', channel: 0, pitch: 36, velocity: 100 / 127 },
          { offset: 4800, op: 'note_off', channel: 0, pitch: 36, velocity: 0 },
        ],
      },
    },
  ]);
  const { vars } = await runSteps(file, { client: fake.client, modulePath: 'F:/abs/Fixture.vst3' });
  assert.deepEqual(fake.methods(), ['load', 'process_start', 'get_parameter', 'upload_schedule']);
  assert.equal(fake.calls[0].params.modulePath, 'F:/abs/Fixture.vst3');
  assert.equal(fake.calls[0].probe, 1);
  const upload = fake.calls[3].params;
  assert.equal(upload.startDelaySamples, 25600);
  assert.deepEqual(upload.entries.map((e) => e.offset), [0, 4800]);
  assert.equal(vars.schedule.baseSample, 30000);
  assert.equal(vars.schedule.end, 34800);
  fake.client.close();
});

test('pause waits for prompt', async () => {
  const fake = makeFake();
  let release;
  const prompts = [];
  const prompt = (text) => {
    prompts.push(text);
    return new Promise((resolve) => { release = resolve; });
  };
  const file = base(
    [
      { call: 'load' },
      { pause: 'Press Enter to start.', answerKey: 'ready' },
      { call: 'get_parameter', params: { id: 1 } },
    ],
    { mode: 'window' },
  );
  const run = runSteps(file, { client: fake.client, prompt });
  await tick();
  await tick();
  assert.deepEqual(fake.methods(), ['load']);
  assert.deepEqual(prompts, ['Press Enter to start.']);
  release('yes');
  const { vars } = await run;
  assert.deepEqual(fake.methods(), ['load', 'get_parameter']);
  assert.equal(vars.ready, 'yes');
  fake.client.close();
});

test('unknown method refused before any call', async () => {
  const fake = makeFake();
  const file = base([{ call: 'load' }, { call: 'press_button', params: {} }]);
  assert.throws(() => validateSteps(file, { allowPause: false }), /unknown method/);
  await assert.rejects(runSteps(file, { client: fake.client }), /unknown method/);
  await tick();
  assert.equal(fake.calls.length, 0);
  fake.client.close();
});

test('headless refuses pause and window before any call', async () => {
  const fake = makeFake();
  const withPause = base([{ call: 'load' }, { pause: 'Press Enter.' }]);
  const windowMode = base([{ call: 'load' }, { call: 'editor_open' }], { mode: 'window' });
  assert.throws(() => validateSteps(withPause, { allowPause: false }), /pause/);
  assert.throws(() => validateSteps(windowMode, { allowPause: false }), /window/);
  // runSteps without a prompt validates with allowPause false.
  await assert.rejects(runSteps(withPause, { client: fake.client }), /pause/);
  await assert.rejects(runSteps(windowMode, { client: fake.client }), /window/);
  await tick();
  assert.equal(fake.calls.length, 0);
  // The same files pass with allowPause.
  validateSteps(withPause, { allowPause: true });
  validateSteps(windowMode, { allowPause: true });
  fake.client.close();
});

test('startDelaySamples 48000 refused, anchorSample 96001 refused', () => {
  const entries = [{ offset: 0, op: 'note_on', channel: 0, pitch: 36, velocity: 1 }];
  assert.throws(
    () => validateSteps(base([{ schedule: { startDelaySamples: 48000, entries } }]), { allowPause: false }),
    /multiple of 256/,
  );
  assert.throws(
    () => validateSteps(base([{ schedule: { anchorSample: 96001, entries } }]), { allowPause: false }),
    /multiple of 256/,
  );
  validateSteps(base([{ schedule: { anchorSample: 96000, entries } }]), { allowPause: false });
  assert.throws(
    () => validateSteps(base([{ schedule: { anchorSample: 96000, startDelaySamples: 256, entries } }]), { allowPause: false }),
    /exactly one/,
  );
});

test('probe field other than 1 in the step file refused', () => {
  assert.throws(() => validateSteps({ ...base([{ call: 'load' }]), probe: 2 }, { allowPause: false }), /probe/);
});

test('probe version: a reply with "probe": 2 rejects the pending call with ProbeVersionError', async () => {
  const fake = makeFake({ probe: 2 });
  await assert.rejects(fake.client.call('echo', { payload: 'x' }), (err) => {
    assert.ok(err instanceof ProbeVersionError);
    assert.match(err.message, /"probe":2/);
    return true;
  });
  assert.equal(fake.client.rejectedMessages.length, 1);
  fake.client.close();
});

// FR-062: the client's rejection carries an error message, also for a message with no pending call (the spike's
// `ready` notification), so a record can show it.
test('probe version: a "probe": 2 notification is refused with an error message in rejections', async () => {
  const notes = [];
  const fake = makeFake({ clientOptions: { onNotification: (m) => notes.push(m) } });
  const ready = JSON.stringify({ jsonrpc: '2.0', probe: 2, method: 'ready', params: { pid: 1 } });
  fake.fromSpike.write(`${ready}\n`);
  await tick();
  assert.equal(notes.length, 0, 'the refused ready never reaches onNotification');
  assert.deepEqual(fake.client.rejectedMessages, [ready]);
  assert.equal(fake.client.rejections.length, 1);
  assert.equal(fake.client.rejections[0].raw, ready);
  assert.equal(fake.client.rejections[0].error, 'probe version mismatch: expected 1, got 2');
  fake.client.close();
});

test('an error reply rejects with RpcError carrying code and data', async () => {
  const fromSpike = new PassThrough();
  const toSpike = new PassThrough();
  const client = new RpcClient(fromSpike, toSpike);
  toSpike.on('data', (chunk) => {
    const msg = JSON.parse(String(chunk));
    const error = { code: -32011, message: 'unknown parameter 9999', data: { id: 9999 } };
    fromSpike.write(`${JSON.stringify({ jsonrpc: '2.0', probe: 1, id: msg.id, error })}\n`);
  });
  await assert.rejects(client.call('param_info', { id: 9999 }), (err) => {
    assert.ok(err instanceof RpcError);
    assert.equal(err.code, -32011);
    assert.deepEqual(err.data, { id: 9999 });
    return true;
  });
  client.close();
});

test('timeout: an unanswered call rejects with /timeout/ and calls onTimeout', async () => {
  const timedOut = [];
  const fake = makeFake({ silent: ['simulate_hang'], clientOptions: { onTimeout: (m) => timedOut.push(m) } });
  await assert.rejects(fake.client.call('simulate_hang', {}, { timeoutMs: 50 }), (err) => {
    assert.ok(err instanceof TimeoutError);
    assert.match(err.message, /timeout/);
    return true;
  });
  assert.deepEqual(timedOut, ['simulate_hang']);
  fake.client.close();
});

test('notes generator', () => {
  const out = compileSchedule(
    {
      anchorSample: 96000,
      notes: {
        pitches: [36, 43, 48],
        velocity: 100 / 127,
        channel: 0,
        durationSamples: 48000,
        gapSamples: { ref: 'tail.tailSamples', plus: 24000 },
      },
    },
    { tail: { tailSamples: 120000 } },
  );
  const v = 100 / 127;
  assert.deepEqual(out, {
    anchorSample: 96000,
    entries: [
      { offset: 0, op: 'note_on', channel: 0, pitch: 36, velocity: v },
      { offset: 48000, op: 'note_off', channel: 0, pitch: 36, velocity: 0 },
      { offset: 192000, op: 'note_on', channel: 0, pitch: 43, velocity: v },
      { offset: 240000, op: 'note_off', channel: 0, pitch: 43, velocity: 0 },
      { offset: 384000, op: 'note_on', channel: 0, pitch: 48, velocity: v },
      { offset: 432000, op: 'note_off', channel: 0, pitch: 48, velocity: 0 },
    ],
  });
});

test('changes generator', () => {
  const out = compileSchedule(
    { startDelaySamples: 25600, changes: { id: 105, values: [0, 1, 0], everySamples: 96000, toController: true } },
    {},
  );
  assert.deepEqual(out, {
    startDelaySamples: 25600,
    entries: [
      { offset: 0, op: 'param', id: 105, value: 0, toController: true },
      { offset: 96000, op: 'param', id: 105, value: 1, toController: true },
      { offset: 192000, op: 'param', id: 105, value: 0, toController: true },
    ],
  });
  // A start offset shifts the whole series; entries of all forms merge in offset order.
  const merged = compileSchedule(
    {
      anchorSample: 96000,
      entries: [{ offset: 100000, op: 'note_on', channel: 0, pitch: 36, velocity: 1 }],
      changes: { id: 105, values: [0, 1], everySamples: 96000, offset: 96000 },
    },
    {},
  );
  assert.deepEqual(merged.entries.map((e) => [e.offset, e.op]), [[96000, 'param'], [100000, 'note_on'], [192000, 'param']]);
});

test('unknown key in a schedule or generator refused', () => {
  const notes = { pitches: [36], velocity: 1, durationSamples: 100, gapSamples: 100, gap: 5 };
  assert.throws(() => validateSteps(base([{ schedule: { anchorSample: 0, notes } }]), { allowPause: false }), /gap/);
  assert.throws(
    () => validateSteps(base([{ schedule: { anchorSample: 0, entires: [] } }]), { allowPause: false }),
    /entires/,
  );
});

test('variant filter', async () => {
  const file = base(
    [
      { call: 'load' },
      { call: 'process_start', params: { wavPath: 'F:/tmp/pair-${variant}.wav' } },
      {
        schedule: {
          anchorSample: 96000,
          entries: [
            { offset: 0, op: 'note_on', channel: 0, pitch: 36, velocity: 1 },
            { offset: 0, op: 'param', id: 100, value: 0.5 },
            { offset: 48000, op: 'param', id: 100, value: 1, variant: 'with' },
            { offset: 96000, op: 'note_off', channel: 0, pitch: 36, velocity: 0, variant: ['with', 'without'] },
          ],
        },
      },
      { call: 'get_parameter', params: { id: 100 }, variant: 'without' },
    ],
    { variants: ['with', 'without'] },
  );
  validateSteps(file, { allowPause: false });
  const withRun = selectVariant(file, 'with');
  const withoutRun = selectVariant(file, 'without');
  const nWith = compileSchedule(withRun.steps[2].schedule, {}).entries;
  const nWithout = compileSchedule(withoutRun.steps[2].schedule, {}).entries;
  assert.equal(nWith.length, 4);
  assert.equal(nWithout.length, 3);
  assert.ok(nWith.every((e) => !('variant' in e)));
  assert.equal(withRun.steps.length, 3);
  assert.equal(withoutRun.steps.length, 4);

  const fake = makeFake();
  await assert.rejects(runSteps(file, { client: fake.client }), /variant/);
  await assert.rejects(runSteps(file, { client: fake.client, variant: 'maybe' }), /variant/);
  await tick();
  assert.equal(fake.calls.length, 0);
  await runSteps(file, { client: fake.client, variant: 'with' });
  assert.deepEqual(fake.methods(), ['load', 'process_start', 'upload_schedule']);
  assert.equal(fake.calls[1].params.wavPath, 'F:/tmp/pair-with.wav');
  assert.equal(fake.calls[2].params.entries.length, 4);
  fake.client.close();

  // A variant tag that the file does not declare is refused.
  const undeclared = base([{ call: 'load', variant: 'with' }]);
  assert.throws(() => validateSteps(undeclared, { allowPause: false }), /variant/);
});

test('saveAs and {ref} resolve into later call params', async () => {
  const fake = makeFake({ results: { get_state: { bytesBase64: 'QUJD', sha256: 'x' } } });
  const file = base([
    { call: 'load' },
    { call: 'get_state', saveAs: 'initial' },
    { call: 'reset', params: { route: 'set_state', bytesBase64: { ref: 'initial.bytesBase64' } } },
  ]);
  const { vars } = await runSteps(file, { client: fake.client });
  assert.equal(fake.calls[2].params.bytesBase64, 'QUJD');
  assert.equal(vars.initial.sha256, 'x');
  fake.client.close();
});

test('waitSamples polls process_stats.currentSample until the target', async () => {
  let current = 0;
  const fake = makeFake({
    results: {
      process_stats: () => {
        const r = { currentSample: current };
        current += 48000;
        return r;
      },
    },
  });
  const file = base([{ call: 'process_start', params: { wavPath: 'F:/tmp/x.wav' } }, { waitSamples: 100000 }]);
  await runSteps(file, { client: fake.client, pollMs: 1 });
  // First read 0 gives the target 100000; then 48000, 96000, 144000.
  assert.deepEqual(fake.methods(), ['process_start', 'process_stats', 'process_stats', 'process_stats', 'process_stats']);
  fake.client.close();
});

test('snapshot runs in Node and sends nothing', async () => {
  const fake = makeFake();
  const seen = [];
  const snapshotAppData = (appData, plugin) => {
    seen.push([appData, plugin]);
    return { updateState: 'absent', uiState: 'absent', files: [] };
  };
  const file = base([{ call: 'load' }, { snapshot: 'appdata', saveAs: 'beforeStop' }, { call: 'stop' }]);
  const { vars } = await runSteps(file, { client: fake.client, appData: 'F:/tmp/ad', snapshotAppData });
  assert.deepEqual(fake.methods(), ['load', 'stop']);
  assert.deepEqual(seen, [['F:/tmp/ad', 'Fixture']]);
  assert.equal(vars.beforeStop.uiState, 'absent');
  fake.client.close();
});

test('stray bytes: a non-JSON line on the fake stdout calls onStray with its bytes', async () => {
  const strays = [];
  const fake = makeFake({ clientOptions: { onStray: (bytes) => strays.push(bytes) } });
  fake.fromSpike.write('plugin says hello\n');
  const result = await fake.client.call('echo', { payload: 'p' });
  assert.deepEqual(result, {});
  assert.equal(strays.length, 1);
  assert.ok(Buffer.isBuffer(strays[0]));
  assert.equal(strays[0].toString('utf8'), 'plugin says hello\n');
  fake.client.close();
});

test('notifications go to onNotification', async () => {
  const notes = [];
  const fake = makeFake({ clientOptions: { onNotification: (m) => notes.push(m) } });
  fake.fromSpike.write(`${JSON.stringify({ jsonrpc: '2.0', probe: 1, method: 'ready', params: { pid: 1 } })}\n`);
  await tick();
  assert.equal(notes.length, 1);
  assert.equal(notes[0].method, 'ready');
  fake.client.close();
});

// FR-015 third bullet: a client that kills the spike records that the WAV may be truncated, with the reason.
test('makeSpikeKiller records each kill of a live child with wavMayBeTruncated, and skips an exited child', () => {
  const child = { exitCode: null, signalCode: null, killed: 0, kill() { this.killed += 1; } };
  const killer = makeSpikeKiller(child);
  assert.deepEqual(killer.kills, []);
  killer.kill('call timeout');
  assert.equal(child.killed, 1);
  assert.equal(killer.kills.length, 1);
  assert.equal(killer.kills[0].reason, 'call timeout');
  assert.equal(killer.kills[0].wavMayBeTruncated, true);
  assert.equal(typeof killer.kills[0].t, 'number');
  child.exitCode = 1;
  killer.kill('after exit');
  assert.equal(child.killed, 1, 'an exited child is not killed again');
  assert.equal(killer.kills.length, 1, 'and no kill is recorded for it');
});
