// SC-005, the failure path (specs/krate-demo-phase9/spec.md SC-005, FR-005, FR-013, FR-015, FR-055; plan.md section
// 3.12 "Detected failure" and `abort`, PD4, PD12, section 7.2 row `capture-failure.test.ts`; tasks.md T040): the host
// killed mid-take, the editor closed mid-take, `abort`, and the recorder exiting early, each through the capture
// controller on vitest fake timers over the in-memory fake host (T030), the fake recorder (T031) and the fake capture
// tools (T035). No case reaches verification, so no recording is decoded. After every case no fake process is left
// unexited.
//
// The harness below is repeated in each capture controller test file: the task's file list (tasks.md T040) holds the
// seven test files and no helper, and a test file cannot import another without running its cases.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { createCaptureController } from '../../src/capture/controller.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import { readCaptureRecord } from '../../src/capture/record.ts';
import type { CaptureRecord, CheckName, FailureCategory, TakeContent, TakeRequest, TakeStarted }
  from '../../src/capture/types.ts';
import { openHostSession } from '../../src/host/adapter.ts';
import type { Clock } from '../../src/host/clock.ts';
import type { ParameterIdMap, VstParamId } from '../../src/host/types.ts';
import { sine, writeFloatWav } from '../helpers/capture-wav.ts';
import { fakeFrameSource, fakeMediaProbe, fakeToolRunner } from '../helpers/fake-capture-tools.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { fakeRecorderLauncher } from '../helpers/fake-recorder.ts';
import type { FakeRecorderScript } from '../helpers/fake-recorder.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const temp = useTempDir('krate-demo-p9-failure-');

// ---- The harness -------------------------------------------------------------------------------------------------------

const TITLE = 'Krate Demo capture take';
const TOKEN = 0x5eed1234;
const RATE = 48000;
const BLOCK = 256;
const CONTENT_SAMPLES = 6 * RATE;
const CLIENT = { x: 8, y: 31, w: 128, h: 80 };
/** FR-013's default grace, the bound for the recorder to be gone after a failure. */
const QUIT_GRACE_MS = 15_000;

/** The fixture's gain parameter as `plugin.listParameters` reports it (fixture-plugin/src/fixture_ids.h:27). */
const DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: 'dB', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false,
    isHidden: false, isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.0',
  },
];
const MAP: ParameterIdMap = { entries: [{ semanticId: 'gain', vstId: 0 as VstParamId }] };

/** The faked `performance.now()` and timers, read at each call: the fake host's, the recorder's and the controller's. */
const fakeClock: Clock = {
  now: () => performance.now(),
  setTimeout: (fn, ms) => setTimeout(fn, ms),
  clearTimeout: (h) => {
    clearTimeout(h as NodeJS.Timeout);
  },
  setInterval: (fn, ms) => setInterval(fn, ms),
  clearInterval: (h) => {
    clearInterval(h as NodeJS.Timeout);
  },
};

interface Rig {
  readonly core: FakeHostCore;
  readonly controller: CaptureController;
  readonly recorders: ReturnType<typeof fakeRecorderLauncher>;
  readonly fake: ReturnType<typeof fakeLauncher>;
  readonly paths: TakeRequest['paths'];
  readonly request: TakeRequest;
  /** The methods the fake host received, in order. */
  methods(): string[];
}

interface Live {
  readonly fake: ReturnType<typeof fakeLauncher>;
  readonly recorders: ReturnType<typeof fakeRecorderLauncher>;
  hostExited: boolean;
}

let live: Live | undefined;

async function flush(rounds = 3): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

type Settled<T> = { ok: true; value: T } | { ok: false; error: unknown };

/** Runs `promise` to settlement, moving the fake clock 20 ms at a time; real time is only a 25 s safety limit. */
async function drive<T>(promise: Promise<T>): Promise<Settled<T>> {
  let result: Settled<T> | undefined;
  promise.then((value) => {
    result = { ok: true, value };
  }, (error: unknown) => {
    result = { ok: false, error };
  });
  const deadline = Date.now() + 25_000;
  while (result === undefined) {
    if (Date.now() > deadline) throw new Error('gave up driving the call (it never settled)');
    await vi.advanceTimersByTimeAsync(20);
    await flush(2);
  }
  return result;
}

async function value<T>(promise: Promise<T>): Promise<T> {
  const settled = await drive(promise);
  if (!settled.ok) throw settled.error;
  return settled.value;
}

/** Moves the fake clock 20 ms at a time until `condition` holds; returns the fake time it took. */
async function advanceUntil(condition: () => boolean): Promise<number> {
  const from = performance.now();
  const deadline = Date.now() + 25_000;
  while (!condition()) {
    if (Date.now() > deadline) throw new Error('gave up waiting (the condition never held)');
    await vi.advanceTimersByTimeAsync(20);
    await flush(2);
  }
  return performance.now() - from;
}

async function rig(recorder: FakeRecorderScript = {}): Promise<Rig> {
  const root = temp.path;
  const recordDir = path.join(root, 'record');
  const workDir = path.join(root, 'work');
  const modulePath = path.join(root, 'Fixture.vst3');
  const toolsDir = path.join(root, 'tools');
  const takeDir = path.join(root, 'take');
  for (const dir of [recordDir, workDir, modulePath, toolsDir, takeDir]) fs.mkdirSync(dir, { recursive: true });
  const hostExe = path.join(root, 'krate_demo_host.exe');
  fs.writeFileSync(hostExe, 'not a real host: the fake launcher never starts it');
  for (const tool of ['ffmpeg.exe', 'ffprobe.exe']) fs.writeFileSync(path.join(toolsDir, tool), 'not a real tool');

  const core = new FakeHostCore({ dump: DUMP });
  const fake = fakeLauncher(() => core);
  const recorders = fakeRecorderLauncher(fakeClock, { firstReportAtMs: 50, reportEveryMs: 50, framesPerReport: 3,
    ...recorder });
  const state: Live = { fake, recorders, hostExited: false };
  live = state;
  const adapter = await value(openHostSession({
    hostExe, modulePath, parameterMap: MAP, presetMap: { entries: [] }, recordDir, workDir,
    env: { ...process.env, ...stubVst3Roots(root).overrides },
    launcher: (exe, args, childEnv) => {
      const child = fake.launcher(exe, args, childEnv);
      child.once('exit', () => {
        state.hostExited = true;
      });
      return child;
    },
  }));
  await value(adapter.presentation.openEditor(TITLE));

  // The host opens its WAV when the loop starts (a header, no frames yet) and finalizes it when the loop stops.
  let startAt = 0;
  let wavPath = '';
  core.on('process.start', (params) => {
    startAt = performance.now();
    wavPath = (params as { wavPath: string }).wavPath;
    writeFloatWav(wavPath, { sampleRate: RATE, frames: 0, channels: [sine(-20), sine(-20)] });
    return 'auto';
  });
  core.on('process.stop', (_params, id) => {
    const blocks = Math.floor(Math.floor(((performance.now() - startAt) * RATE) / 1000) / BLOCK);
    const frames = blocks * BLOCK;
    writeFloatWav(wavPath, { sampleRate: RATE, frames, channels: [sine(-20), sine(-20)] });
    core.reply(id, {
      steps: [
        { step: 'note_offs', thread: 'audio' }, { step: 'tail_blocks', thread: 'audio' },
        { step: 'wav_closed', thread: 'writer' }, { step: 'setProcessing(false)', thread: 'ui' },
        { step: 'setActive(false)', thread: 'ui' },
      ],
      tailBlocks: 0, blocks, frames, wavFrames: frames, wavRingOverflows: 0, mirrorOverflows: 0, releasedNotes: [],
    });
    return 'none';
  });

  const tools = fakeToolRunner({ windows: { [TITLE]: { found: true, client: CLIENT } } });
  const controller = createCaptureController({
    launchRecorder: recorders.launcher, runTool: tools.run,
    // No case here reaches verification: a probe or decode would fail loudly.
    mediaProbe: fakeMediaProbe({ facts: 'fail', timesMs: 'fail' }).seam,
    frameSource: fakeFrameSource({ frames: [] }).seam,
    clock: fakeClock, token: () => TOKEN,
  });
  const paths = {
    video: path.join(takeDir, 'screen-recording.mkv'), wav: path.join(takeDir, 'plugin-audio.wav'),
    record: path.join(takeDir, 'capture-record.json'), log: path.join(takeDir, 'take-log.jsonl'),
  };
  const request: TakeRequest = {
    takeId: 'seg01.take01', host: adapter, editorTitle: TITLE, process: { pacing: 'realtime' },
    env: { KRATE_DEMO_FFMPEG: toolsDir, PATH: '' }, paths,
    configuration: { videoSize: { width: CLIENT.w, height: CLIENT.h } },
  };
  return { core, controller, recorders, fake, paths, request, methods: () => core.received.map((m) => m.method) };
}

function contentOf(started: TakeStarted): TakeContent {
  return { contentEndSample: started.contentStartSample + CONTENT_SAMPLES, markers: [], audibleIntervals: [],
    visibleChanges: [] };
}

/** The record names `category`, lists the failing check carrying it, and is the file at the record path. */
function expectFailed(r: Rig, record: CaptureRecord, category: FailureCategory, checkName: CheckName): void {
  expect(record.outcome).toBe('failed');
  expect(record.category).toBe(category);
  expect(record.failures.map((f) => [f.check, f.category])).toContainEqual([checkName, category]);
  expect(readCaptureRecord(r.paths.record)).toEqual(record);
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(async () => {
  const state = live;
  live = undefined;
  let leftRecorders = 0;
  if (state !== undefined) {
    leftRecorders = state.recorders.recorders.filter((x) => !x.exited).length;
    for (const recorder of state.recorders.recorders) recorder.kill();
    if (state.fake.spawns.length > 0 && !state.hostExited) {
      state.fake.last().exitWith(1, null);
      const deadline = Date.now() + 5000;
      const exited = (): boolean => state.hostExited;
      while (!exited() && Date.now() < deadline) {
        await vi.advanceTimersByTimeAsync(0);
        await flush(1);
      }
    }
  }
  vi.useRealTimers();
  // SC-005: no recorder or host process object is left unexited after any case.
  expect(leftRecorders).toBe(0);
  expect(state === undefined || state.fake.spawns.length === 0 || state.hostExited).toBe(true);
});

// ---- SC-005 ------------------------------------------------------------------------------------------------------------

describe('SC-005: a take that ends on a failure', () => {
  it('the host killed mid-take gives host_failed with the session record, the log and the partial files', async () => {
    const r = await rig();
    const started = await value(r.controller.start(r.request));
    const recorder = r.recorders.last();
    r.fake.last().exitWith(1, null);
    const gone = await advanceUntil(() => recorder.exited);
    expect(gone).toBeLessThan(QUIT_GRACE_MS);
    expect(r.controller.status().state).toBe('failed');

    const record = await value(r.controller.finish(contentOf(started)));
    expectFailed(r, record, 'host_failed', 'recording');
    expect(record.outcome).not.toBe('completed');
    expect(record.host.sessionRecord).not.toBeNull();
    expect(fs.existsSync(record.host.sessionRecord ?? '')).toBe(true);
    expect(fs.existsSync(r.paths.log)).toBe(true);
    expect(record.files.log).toBe(r.paths.log);
    expect(record.files.video?.path).toBe(r.paths.video);
    expect(record.files.wav?.path).toBe(r.paths.wav);
    expect(fs.existsSync(r.paths.video)).toBe(true);
    expect(fs.existsSync(r.paths.wav)).toBe(true);
    expect(recorder.killed).toBe(true);
    for (const name of ['source', 'audio', 'completed', 'readable', 'duration', 'latency', 'not_clipped',
      'window_kept', 'ui_updates']) {
      expect(record.checks.find((c) => c.name === name)).toMatchObject({ pass: false, category: null,
        message: 'not run: host_failed', measured: {} });
    }
  });

  it('editor.closed mid-take gives window_closed', async () => {
    const r = await rig();
    const started = await value(r.controller.start(r.request));
    r.core.notify('editor.closed', { byUser: true });
    await advanceUntil(() => r.recorders.last().exited);
    expect(r.controller.status().state).toBe('failed');
    const record = await value(r.controller.finish(contentOf(started)));
    expectFailed(r, record, 'window_closed', 'recording');
    expect(r.methods()).toContain('process.stop');
  });

  it('abort gives aborted and the host records a transport.panic', async () => {
    const r = await rig();
    await value(r.controller.start(r.request));
    const before = r.methods().length;
    const record = await value(r.controller.abort('the operator stopped the take'));
    expectFailed(r, record, 'aborted', 'recording');
    expect(record.failures[0]?.message).toContain('the operator stopped the take');
    const after = r.methods().slice(before);
    expect(after).toContain('transport.panic');
    expect(after.indexOf('transport.panic')).toBeLessThan(after.indexOf('process.stop'));
    expect(r.recorders.last().exited).toBe(true);
  });

  it('the recorder exiting early gives recorder_exited', async () => {
    const r = await rig({ exitAtMs: 3000, exitCode: 1 });
    const started = await value(r.controller.start(r.request));
    await advanceUntil(() => r.recorders.last().exited);
    const record = await value(r.controller.finish(contentOf(started)));
    expectFailed(r, record, 'recorder_exited', 'recording');
    expect(record.recorder.exitCode).toBe(1);
    expect(record.recorder.killed).toBe(false);
  });
});
