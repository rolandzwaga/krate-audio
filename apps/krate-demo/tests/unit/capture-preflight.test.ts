// SC-006, the preflight and the start checks before anything runs (specs/krate-demo-phase9/spec.md SC-006, FR-006,
// FR-010, FR-011, FR-041; plan.md section 3.12 start steps 1 to 3 and 7, section 7.2 row `capture-preflight.test.ts`;
// tasks.md T040): through `preflight(env)` and the `ToolRunner` seam, and through `start` over the in-memory fake host
// (T030) with the fake capture tools (T035), on vitest fake timers. No case launches a recorder.
//
// The harness below is repeated in each capture controller test file: the task's file list (tasks.md T040) holds the
// seven test files and no helper, and a test file cannot import another without running its cases.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { createCaptureController } from '../../src/capture/controller.ts';
import { CaptureTakeFailed } from '../../src/capture/errors.ts';
import { DDAGRAB_OPTIONS } from '../../src/capture/ffmpeg-recorder.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import { readCaptureRecord } from '../../src/capture/record.ts';
import type { CaptureRecord, CheckName, FailureCategory, TakeRequest } from '../../src/capture/types.ts';
import { openHostSession } from '../../src/host/adapter.ts';
import type { Clock } from '../../src/host/clock.ts';
import type { ParameterIdMap, ProcessConfiguration, VstParamId } from '../../src/host/types.ts';
import { fakeFrameSource, fakeMediaProbe, fakeToolRunner } from '../helpers/fake-capture-tools.ts';
import type { FakeToolRunner, ToolScript } from '../helpers/fake-capture-tools.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import type { FakeHostOptions } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { fakeRecorderLauncher } from '../helpers/fake-recorder.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const temp = useTempDir('krate-demo-p9-preflight-');

// ---- The harness -------------------------------------------------------------------------------------------------------

const TITLE = 'Krate Demo capture take';
const TOKEN = 0x5eed1234;
const CLIENT = { x: 8, y: 31, w: 128, h: 80 };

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

interface RigOptions {
  readonly host?: FakeHostOptions;
  readonly tools?: ToolScript;
}

interface Rig {
  readonly core: FakeHostCore;
  readonly controller: CaptureController;
  readonly recorders: ReturnType<typeof fakeRecorderLauncher>;
  readonly tools: FakeToolRunner;
  readonly paths: TakeRequest['paths'];
  /** `KRATE_DEMO_FFMPEG` names a folder holding both tools; `PATH` is empty. */
  readonly env: NodeJS.ProcessEnv;
  request(process?: ProcessConfiguration, env?: NodeJS.ProcessEnv): TakeRequest;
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

async function rig(o: RigOptions = {}): Promise<Rig> {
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

  const core = new FakeHostCore({ dump: DUMP, ...o.host });
  const fake = fakeLauncher(() => core);
  const recorders = fakeRecorderLauncher(fakeClock, { firstReportAtMs: 50, reportEveryMs: 50, framesPerReport: 3 });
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

  const tools = fakeToolRunner({ windows: { [TITLE]: { found: true, client: CLIENT } }, ...o.tools });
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
  const env: NodeJS.ProcessEnv = { KRATE_DEMO_FFMPEG: toolsDir, PATH: '' };
  return {
    core, controller, recorders, tools, paths, env,
    request: (processConfig = { pacing: 'realtime' }, takeEnv = env) => ({
      takeId: 'seg01.take01', host: adapter, editorTitle: TITLE, process: processConfig, env: takeEnv, paths,
      configuration: { videoSize: { width: CLIENT.w, height: CLIENT.h } },
    }),
    methods: () => core.received.map((m) => m.method),
  };
}

/** A start that fails: the record `CaptureTakeFailed` carries, checked against the file. */
async function startFails(r: Rig, request: TakeRequest = r.request()): Promise<CaptureRecord> {
  const settled = await drive(r.controller.start(request));
  if (settled.ok) throw new Error('expected start to fail; it resolved');
  expect(settled.error).toBeInstanceOf(CaptureTakeFailed);
  const record = (settled.error as CaptureTakeFailed).record;
  expect(readCaptureRecord(r.paths.record)).toEqual(record);
  return record;
}

/** The record names `category` and lists the failing check that carries it. */
function expectFailed(record: CaptureRecord, category: FailureCategory, checkName: CheckName): void {
  expect(record.outcome).toBe('failed');
  expect(record.category).toBe(category);
  expect(record.failures.map((f) => [f.check, f.category])).toContainEqual([checkName, category]);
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
  // No fake process is left unexited after a case (tasks.md T040).
  expect(leftRecorders).toBe(0);
  expect(state === undefined || state.fake.spawns.length === 0 || state.hostExited).toBe(true);
});

// ---- SC-006 ------------------------------------------------------------------------------------------------------------

describe('SC-006: preflight(env)', () => {
  it('an empty PATH and no KRATE_DEMO_FFMPEG fail recorder_unavailable naming both', async () => {
    const r = await rig();
    const result = await value(r.controller.preflight({ PATH: '' }));
    expect(result).toMatchObject({ ok: false, category: 'recorder_unavailable' });
    if (result.ok) throw new Error('unreachable');
    expect(result.message).toContain('KRATE_DEMO_FFMPEG');
    expect(result.message).toContain('PATH');
    expect(r.tools.calls).toHaveLength(0);
  });

  it('the same environment fails a take before anything starts', async () => {
    const r = await rig();
    const record = await startFails(r, r.request({ pacing: 'realtime' }, { PATH: '' }));
    expectFailed(record, 'recorder_unavailable', 'preflight');
    expect(record.checks.find((c) => c.name === 'preflight')?.message).toContain('KRATE_DEMO_FFMPEG');
    expect(r.recorders.recorders).toHaveLength(0);
    expect(r.methods()).not.toContain('process.configure');
  });

  it('a ddagrab without offset_x fails naming it', async () => {
    const r = await rig({ tools: { ddagrab: { options: ['output_idx', 'draw_mouse', 'framerate', 'video_size',
      'offset_y', 'dup_frames'] } } });
    const result = await value(r.controller.preflight(r.env));
    expect(result).toMatchObject({ ok: false, category: 'recorder_unavailable' });
    if (result.ok) throw new Error('unreachable');
    expect(result.message).toContain('offset_x');
  });

  it('a ddagrab without dup_frames and with the six required options passes', async () => {
    const r = await rig({ tools: { ddagrab: { options: [...DDAGRAB_OPTIONS] } } });
    const result = await value(r.controller.preflight(r.env));
    expect(result).toMatchObject({ ok: true, notificationState: 'QUNS_QUIET_TIME', warnings: [] });
    if (!result.ok) throw new Error('unreachable');
    expect(result.ffmpeg).toBe(path.join(r.env.KRATE_DEMO_FFMPEG ?? '', 'ffmpeg.exe'));
    expect(result.ffmpegVersion).toMatch(/^ffmpeg version /);
    expect(result.ffprobeVersion).toMatch(/^ffprobe version /);
  });
});

describe('SC-006: the start checks before the recorder and the loop', () => {
  it('a host without the slate capability fails slate_unsupported before any recorder starts', async () => {
    const r = await rig({ host: { slate: false } });
    const record = await startFails(r);
    expectFailed(record, 'slate_unsupported', 'start');
    expect(r.recorders.recorders).toHaveLength(0);
    expect(r.methods()).not.toContain('process.start');
  });

  it('a requested pacing of unpaced fails host_not_realtime before the loop starts', async () => {
    const r = await rig();
    const record = await startFails(r, r.request({ pacing: 'unpaced' }));
    expectFailed(record, 'host_not_realtime', 'start');
    expect(record.host.pacing).toBe('unpaced');
    expect(r.methods()).not.toContain('process.start');
    expect(r.recorders.recorders).toHaveLength(0);
  });

  it('a host answering unpaced to a realtime request fails host_not_realtime before the loop starts', async () => {
    const r = await rig();
    r.core.on('process.configure', (_params, id) => {
      r.core.reply(id, { sampleRate: 48000, blockSize: 256, channels: 'stereo', tempo: 120,
        timeSignature: { numerator: 4, denominator: 4 }, pacing: 'unpaced', wavRingBlocks: 375, mirrorCapacity: 4096,
        tailBlocks: 2, maxPointsPerBlock: 32, maxEventsPerBlock: 512 });
      return 'none';
    });
    const record = await startFails(r);
    expectFailed(record, 'host_not_realtime', 'start');
    expect(r.methods()).toContain('process.configure');
    expect(r.methods()).not.toContain('process.start');
    expect(r.recorders.recorders).toHaveLength(0);
  });
});
