// The engine tests' capture fake and project builder (specs/krate-demo-phase10/plan.md section 7.1 rows
// `scripted-capture.ts` and `engine-project.ts`; tasks.md T019). `scriptedCapture` runs against the real adapter over
// `FakeHostCore` and `fakeLauncher` on vitest fake timers; every record it returns is read back from its file through
// `readCaptureRecord` (the capture-record schema). `buildEngineProject` writes only below the test's temp directory.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { CaptureRefusal, CaptureTakeFailed } from '../../src/capture/errors.ts';
import { readCaptureRecord } from '../../src/capture/record.ts';
import type { CaptureRecord, TakeRequest } from '../../src/capture/types.ts';
import { readWav } from '../../src/capture/wav.ts';
import { requireCurrentInputs } from '../../src/cli/validation-inputs.ts';
import { openHostSession } from '../../src/host/adapter.ts';
import type { Clock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import type { ParameterIdMap, VstParamId } from '../../src/host/types.ts';
import { bundleSha256 } from '../../src/metadata/bundle-hash.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sine, writeFloatWav } from '../helpers/capture-wav.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import { makeRunContext, openTestSession } from '../helpers/engine-run-context.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const temp = useTempDir('krate-demo-p10-helpers-');

const PROFUNDUM_SNAPSHOT = fileURLToPath(new URL('../fixtures/demo-files/profundum/plugin-metadata.json', import.meta.url));
const PROFUNDUM_DEMO = fileURLToPath(new URL('../fixtures/demo-files/profundum/demo.json', import.meta.url));

/** The fixture's gain parameter as `plugin.listParameters` reports it (as tests/unit/capture-takes.test.ts does). */
const DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: 'dB', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false,
    isHidden: false, isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.0',
  },
];
const MAP: ParameterIdMap = { entries: [{ semanticId: 'gain', vstId: 0 as VstParamId }] };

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
  promise.then((v) => {
    result = { ok: true, value: v };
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

async function failure(promise: Promise<unknown>): Promise<unknown> {
  const settled = await drive(promise);
  if (settled.ok) throw new Error('expected a rejection; the call resolved');
  return settled.error;
}

function sha256(file: string): string {
  return createHash('sha256').update(fs.readFileSync(file)).digest('hex');
}

interface HostRig {
  readonly core: FakeHostCore;
  readonly adapter: HostAdapter;
  /** A take request on its own new directory below the temp root. */
  request(takeId: string): TakeRequest;
}

let open: HostAdapter | undefined;

async function hostRig(): Promise<HostRig> {
  const root = temp.path;
  const recordDir = path.join(root, 'record');
  const workDir = path.join(root, 'work');
  const modulePath = path.join(root, 'Fixture.vst3');
  for (const dir of [recordDir, workDir, modulePath]) fs.mkdirSync(dir, { recursive: true });
  const hostExe = path.join(root, 'krate_demo_host.exe');
  fs.writeFileSync(hostExe, 'not a real host: the fake launcher never starts it');
  const core = new FakeHostCore({ dump: DUMP });
  const fake = fakeLauncher(() => core);
  const adapter = await value(openHostSession({
    hostExe, modulePath, parameterMap: MAP, presetMap: { entries: [] }, recordDir, workDir,
    env: { ...process.env, ...stubVst3Roots(root).overrides }, launcher: fake.launcher,
  }));
  open = adapter;
  return {
    core,
    adapter,
    request: (takeId) => {
      const dir = path.join(root, 'takes', takeId);
      fs.mkdirSync(dir, { recursive: true });
      return {
        takeId, host: adapter, editorTitle: 'Krate Demo helper take', process: { pacing: 'realtime' },
        env: { PATH: '' },
        paths: {
          video: path.join(dir, 'screen-recording.mkv'), wav: path.join(dir, 'plugin-audio.wav'),
          record: path.join(dir, 'capture-record.json'), log: path.join(dir, 'capture-log.jsonl'),
        },
        configuration: { videoSize: { width: 960, height: 600 } },
      };
    },
  };
}

function methods(core: FakeHostCore): string[] {
  return core.received.map((m) => m.method);
}

/** The record as written at `take.paths.record`, read through the schema, equals the one returned. */
function expectOnDisk(take: TakeRequest, record: CaptureRecord): void {
  expect(readCaptureRecord(take.paths.record)).toEqual(record);
}

beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});

afterEach(async () => {
  const adapter = open;
  open = undefined;
  if (adapter !== undefined) await drive(adapter.shutdown());
  vi.useRealTimers();
});

describe('scriptedCapture', () => {
  it('is a CaptureController whose start configures and starts the host loop and resolves TakeStarted', async () => {
    const r = await hostRig();
    const capture = scriptedCapture({}, { clock: fakeClock });
    expect(capture.component).toBe('capture');
    expect(capture.status().state).toBe('idle');
    const take = r.request('seg01.take01');
    const started = await value(capture.start(take));
    expect(started.takeId).toBe('seg01.take01');
    expect(started.sampleRate).toBe(48000);
    expect(started.blockSize).toBe(256);
    expect(Number.isInteger(started.contentStartSample) && started.contentStartSample >= 0).toBe(true);
    const sent = methods(r.core);
    expect(sent.indexOf('process.configure')).toBeGreaterThanOrEqual(0);
    expect(sent.indexOf('process.start')).toBeGreaterThan(sent.indexOf('process.configure'));
    const startParams = r.core.received.find((m) => m.method === 'process.start')?.params;
    expect(startParams).toMatchObject({ wavPath: take.paths.wav });
    expect(capture.status().state).toBe('recording');
  });

  it('finish panics and stops the loop and resolves a completed record whose files hash to their bytes', async () => {
    const r = await hostRig();
    const capture = scriptedCapture({}, { clock: fakeClock });
    const take = r.request('seg01.take01');
    const started = await value(capture.start(take));
    const before = methods(r.core).length;
    const record = await value(capture.finish({ contentEndSample: started.contentStartSample + 48000,
      markers: [{ path: '/segments/0/actions/1', marker: 'intro', sample: started.contentStartSample + 100 }],
      audibleIntervals: [], visibleChanges: [] }));
    const after = methods(r.core).slice(before);
    expect(after.indexOf('transport.panic')).toBeGreaterThanOrEqual(0);
    expect(after.indexOf('process.stop')).toBeGreaterThan(after.indexOf('transport.panic'));
    expect(record.outcome).toBe('completed');
    expect(record.category).toBeNull();
    expect(record.takeId).toBe('seg01.take01');
    expect(record.checks.every((c) => c.pass)).toBe(true);
    expect(record.content).toEqual({ startSample: started.contentStartSample,
      endSample: started.contentStartSample + 48000 });
    expect(record.markers.map((m) => [m.path, m.marker, m.sample]))
      .toEqual([['/segments/0/actions/1', 'intro', started.contentStartSample + 100]]);
    expect(record.files.video).toEqual({ path: take.paths.video, bytes: fs.statSync(take.paths.video).size,
      sha256: sha256(take.paths.video) });
    expect(record.files.wav).toEqual({ path: take.paths.wav, bytes: fs.statSync(take.paths.wav).size,
      sha256: sha256(take.paths.wav) });
    expect(record.files.log).toBe(take.paths.log);
    expect(fs.existsSync(take.paths.log)).toBe(true);
    expectOnDisk(take, record);
    expect(capture.status().state).toBe('completed');
    expect(capture.records).toEqual([record]);
  });

  it('a scripted start failure rejects CaptureTakeFailed with the category and starts no loop', async () => {
    const r = await hostRig();
    const capture = scriptedCapture({ attempts: [{ fail: { at: 'start', category: 'window_off_output' } }] },
      { clock: fakeClock });
    const take = r.request('seg01.take01');
    const error = await failure(capture.start(take));
    expect(error).toBeInstanceOf(CaptureTakeFailed);
    const record = (error as CaptureTakeFailed).record;
    expect(record.outcome).toBe('failed');
    expect(record.category).toBe('window_off_output');
    expect(record.failures).toEqual([{ check: 'start', category: 'window_off_output',
      message: expect.stringContaining('window_off_output') as unknown }]);
    expect(record.files.video).toBeNull();
    expect(record.files.wav).toBeNull();
    expect(record.content).toBeNull();
    expectOnDisk(take, record);
    expect(methods(r.core)).not.toContain('process.start');
    expect(capture.status().state).toBe('failed');
  });

  it('a scripted finish failure resolves a failed record after panic and stop', async () => {
    const r = await hostRig();
    const capture = scriptedCapture({ attempts: [{ fail: { at: 'finish', category: 'recorder_stalled' } }] },
      { clock: fakeClock });
    const take = r.request('seg01.take01');
    const started = await value(capture.start(take));
    const record = await value(capture.finish({ contentEndSample: started.contentStartSample + 4800, markers: [],
      audibleIntervals: [], visibleChanges: [] }));
    expect(methods(r.core)).toContain('process.stop');
    expect(record.outcome).toBe('failed');
    expect(record.category).toBe('recorder_stalled');
    expect(record.failures.map((f) => [f.check, f.category])).toEqual([['recording', 'recorder_stalled']]);
    expect(record.files.video?.sha256).toBe(sha256(take.paths.video));
    expect(record.files.wav?.sha256).toBe(sha256(take.paths.wav));
    expectOnDisk(take, record);
  });

  it('startDelayMs holds start pending in fake time', async () => {
    const r = await hostRig();
    const capture = scriptedCapture({ attempts: [{ startDelayMs: 5000 }] }, { clock: fakeClock });
    const take = r.request('seg01.take01');
    const t0 = performance.now();
    let settled = false;
    const pending = capture.start(take);
    pending.then(() => {
      settled = true;
    }, () => {
      settled = true;
    });
    await vi.advanceTimersByTimeAsync(4000);
    await flush();
    expect(settled).toBe(false);
    expect(capture.status().state).toBe('starting');
    await value(pending);
    const elapsed = performance.now() - t0;
    expect(elapsed).toBeGreaterThanOrEqual(5000);
    expect(elapsed).toBeLessThan(5100);
  });

  it('abort is accepted in starting and in recording and resolves an aborted record', async () => {
    const r = await hostRig();
    const capture = scriptedCapture({ attempts: [{ startDelayMs: 5000 }, {}] }, { clock: fakeClock });

    // Starting: the pending start rejects with the aborted record, and the loop it started is stopped.
    const first = r.request('seg01.take01');
    const pending = capture.start(first);
    const rejected = drive(pending);
    await vi.advanceTimersByTimeAsync(1000);
    await flush();
    const aborted = await value(capture.abort('user abort'));
    expect(aborted.outcome).toBe('failed');
    expect(aborted.category).toBe('aborted');
    expect(aborted.failures.map((f) => f.check)).toEqual(['start']);
    expect(aborted.failures[0]?.message).toContain('user abort');
    const settled = await rejected;
    expect(settled.ok).toBe(false);
    expect(!settled.ok && settled.error instanceof CaptureTakeFailed ? settled.error.record : null).toEqual(aborted);
    expectOnDisk(first, aborted);
    expect(methods(r.core).filter((m) => m === 'process.stop')).toHaveLength(1);

    // Recording: panic and stop, the files written, the record aborted at `recording`.
    const second = r.request('seg01.take02');
    await value(capture.start(second));
    const before = methods(r.core).length;
    const abortedTwo = await value(capture.abort('second abort'));
    const after = methods(r.core).slice(before);
    expect(after).toContain('transport.panic');
    expect(after).toContain('process.stop');
    expect(abortedTwo.category).toBe('aborted');
    expect(abortedTwo.failures.map((f) => f.check)).toEqual(['recording']);
    expect(abortedTwo.files.wav?.sha256).toBe(sha256(second.paths.wav));
    expectOnDisk(second, abortedTwo);

    // No take: refused with no_take.
    const refusal = await failure(capture.abort('nothing to end'));
    expect(refusal).toBeInstanceOf(CaptureRefusal);
    expect((refusal as CaptureRefusal).name_).toBe('no_take');
  });

  it('per-attempt onStart and onFinish hooks run at their moment', async () => {
    const r = await hostRig();
    const order: string[] = [];
    const marker = path.join(temp.path, 'hook-wrote-this.txt');
    const capture = scriptedCapture({
      attempts: [
        {
          fail: { at: 'finish', category: 'frames_dropped' },
          onFinish: (record) => {
            order.push(`onFinish0 ${record.outcome}`);
            fs.writeFileSync(marker, 'written from the finish hook\n');
          },
        },
        {
          onStart: (take) => {
            order.push(`onStart1 ${take.takeId}`);
          },
        },
      ],
    }, { clock: fakeClock });

    const first = await value(capture.start(r.request('seg01.take01')));
    const finished = capture.finish({ contentEndSample: first.contentStartSample + 4800, markers: [],
      audibleIntervals: [], visibleChanges: [] });
    void finished.then(() => order.push('finish resolved'));
    await value(finished);
    await flush();
    expect(fs.existsSync(marker)).toBe(true);

    const second = capture.start(r.request('seg01.take02'));
    void second.then(() => order.push('start resolved'));
    await value(second);
    await flush();
    expect(order).toEqual(['onFinish0 failed', 'finish resolved', 'onStart1 seg01.take02', 'start resolved']);
  });

  it('scriptedCapture writes a real WAV when asked', async () => {
    const r = await hostRig();
    const asked: { file: string; take: unknown; wrote: Buffer }[] = [];
    const capture = scriptedCapture({ attempts: [
      {
        writeWav: (file, take) => {
          writeFloatWav(file, { sampleRate: take.sampleRate, frames: take.contentEndSample, channels: [sine(-20), sine(-20)] });
          asked.push({ file, take, wrote: fs.readFileSync(file) });
        },
      },
      {},
    ] }, { clock: fakeClock });
    const record = async (take: TakeRequest): Promise<{ record: CaptureRecord; contentStartSample: number }> => {
      const { contentStartSample } = await value(capture.start(take));
      return { contentStartSample, record: await value(capture.finish({ contentEndSample: contentStartSample + 4800,
        markers: [], audibleIntervals: [], visibleChanges: [] })) };
    };

    const real = r.request('seg01.take01');
    const first = await record(real);
    expect(asked.map(({ file, take }) => ({ file, take }))).toEqual([{ file: real.paths.wav, take: { sampleRate: 48000,
      contentStartSample: first.contentStartSample, contentEndSample: first.contentStartSample + 4800 } }]);
    const onDisk = fs.readFileSync(real.paths.wav);
    expect(asked[0]?.wrote.equals(onDisk)).toBe(true);
    expect(first.record.files.wav).toEqual({ path: real.paths.wav, bytes: onDisk.length, sha256: sha256(real.paths.wav) });
    const read = await readWav(real.paths.wav);
    expect(read.ok ? read.wav : read.reason).toMatchObject({ sampleRate: 48000, channels: 2,
      frames: first.contentStartSample + 4800 });
    expectOnDisk(real, first.record);

    // The entry beside it has no `writeWav`: the stub text, as before.
    const stub = r.request('seg01.take02');
    const second = await record(stub);
    expect(asked).toHaveLength(1);
    expect(fs.readFileSync(stub.paths.wav, 'utf8')).toBe('scripted capture audio seg01.take02\n');
    expect(second.record.files.wav).toEqual({ path: stub.paths.wav, bytes: 36, sha256: sha256(stub.paths.wav) });
  });

  it('the range of a measuring is in the call list, and nothing of it is in the record, the log or a file', async () => {
    const r = await hostRig();
    const capture = scriptedCapture({}, { clock: fakeClock });
    const take = r.request('seg01.take01');
    const started = await value(capture.start(take));
    const contentEndSample = started.contentStartSample + 48000;
    const measuring = { startSample: contentEndSample + 7919, endSample: contentEndSample + 104729 };
    const record = await value(capture.finish({ contentEndSample, markers: [], audibleIntervals: [], visibleChanges: [],
      measuring }));
    expect(capture.calls.at(-1)).toMatchObject({ method: 'finish', content: { measuring } });
    expectOnDisk(take, record);
    const written = Object.values(take.paths).map((file) => fs.readFileSync(file, 'utf8')).join('\n');
    const planted = `${written}${JSON.stringify({ measuring })}`;
    for (const word of ['measuring', String(measuring.startSample), String(measuring.endSample)]) {
      expect(written, word).not.toContain(word);
      expect(planted, word).toContain(word);
    }
  });

  it('calls lists the call order and preflight returns the scripted result', async () => {
    const r = await hostRig();
    const plain = scriptedCapture({}, { clock: fakeClock });
    const ok = await value(plain.preflight({ PATH: '' }));
    expect(ok.ok).toBe(true);
    expect(ok.ok ? ok.warnings : null).toEqual([]);

    const capture = scriptedCapture({ notificationsNotSuppressed: true }, { clock: fakeClock });
    const warned = await value(capture.preflight({ PATH: '' }));
    expect(warned.ok ? warned.warnings.map((w) => w.name) : null).toEqual(['notifications_not_suppressed']);
    const take = r.request('seg01.take01');
    const started = await value(capture.start(take));
    const record = await value(capture.finish({ contentEndSample: started.contentStartSample + 4800, markers: [],
      audibleIntervals: [], visibleChanges: [] }));
    expect(record.warnings.map((w) => w.name)).toEqual(['notifications_not_suppressed']);
    expectOnDisk(take, record);
    await failure(capture.abort('late'));
    expect(capture.calls.map((c) => c.method)).toEqual(['preflight', 'start', 'finish', 'abort']);
    const startCall = capture.calls[1];
    expect(startCall?.method === 'start' ? startCall.take : null).toBe(take);

    const refused = scriptedCapture({ preflight: { ok: false, category: 'recorder_unavailable', message: 'no ffmpeg' } },
      { clock: fakeClock });
    expect(await value(refused.preflight({}))).toEqual({ ok: false, category: 'recorder_unavailable',
      message: 'no ffmpeg' });
  });
});

// specs/krate-demo-phase23/tasks.md T033.
describe('makeRunContext: the seams of the measuring', () => {
  const ELEMENT = 'main.knob_control';
  const AREA = { x: 100, y: 60, width: 40, height: 24 };
  const SCHEMA: PresentationSchemaDocument = {
    apiVersion: { major: 1, minor: 0 }, pluginId: 'scripted_synth', schemaRevision: 1, schemaGeneration: 1,
    elements: [{ id: ELEMENT, type: 'control', label: 'Knob', actions: ['highlight', 'clear_highlight'] }],
    actionTypes: ['highlight', 'clear_highlight'], capabilities: ['highlighting'],
    highlightStyles: ['demo_focus', 'measure_dark', 'measure_light'],
  };

  it('the needed areas are those of the segment, or the list that a test gives', async () => {
    const plain = await value(makeRunContext(path.join(temp.path, 'plain')));
    const [seg] = plain.ctx.compiled.segments;
    if (seg === undefined) throw new Error('the demo has no segment');
    const areas = [{ elementId: ELEMENT, afterAction: null, shotIndexes: [] }];
    expect(plain.ctx.deps.neededAreas(seg)).toEqual([]);
    expect(plain.ctx.deps.neededAreas({ ...seg, neededAreas: areas })).toBe(areas);
    const given = await value(makeRunContext(path.join(temp.path, 'given'), { deps: { neededAreas: () => areas } }));
    expect(given.ctx.deps.neededAreas(seg)).toBe(areas);
  });

  it("the frames of a take's video show what the plugin showed, at the time that the take's record gives", async () => {
    const rc = await value(makeRunContext(temp.path, { host: { presentation: { schema: SCHEMA, areas: { [ELEMENT]: AREA } } } }));
    const { host } = await value(openTestSession(rc));
    open = host;
    await value(host.presentation.openEditor('Krate Demo helper take'));
    const dir = path.join(temp.path, 'take');
    fs.mkdirSync(dir);
    const started = await value(rc.capture.start({ takeId: 'seg01.take01', host, editorTitle: 'Krate Demo helper take',
      process: rc.ctx.cfg.process, env: {}, configuration: rc.ctx.cfg.capture, paths: {
        video: path.join(dir, 'screen-recording.mkv'), wav: path.join(dir, 'plugin-audio.wav'),
        record: path.join(dir, 'capture-record.json'), log: path.join(dir, 'capture-log.jsonl') } }));
    await vi.advanceTimersByTimeAsync(2000);
    await value(host.presentationApi.performAction({ elementId: ELEMENT, action: 'highlight', arguments: { style: 'measure_dark' } }));
    const { lastBlock } = await value(host.stats());
    const darkSample = Number(lastBlock?.projectTimeSamples) + started.sampleRate / 10; // 100 ms later
    await vi.advanceTimersByTimeAsync(200);
    const record = await value(rc.capture.finish({ contentEndSample: started.contentStartSample + 4800, markers: [],
      audibleIntervals: [], visibleChanges: [] }));

    const { files, latency, configuration } = record;
    if (files.video === null || latency === null) throw new Error('the take has no video');
    const size = configuration.videoSize;
    const videoMs = (darkSample * 1000) / started.sampleRate + latency.preRollOffsetMs;
    const wanted = Math.floor((videoMs * configuration.frameRate) / 1000);
    const dark: number[] = [];
    let index = 0;
    for await (const frame of rc.ctx.deps.frameSource().frames(files.video.path, size)) {
      if (frame[AREA.y * size.width + AREA.x] === 16) dark.push(index);
      index += 1;
    }
    expect(dark).toContain(wanted);
    expect(wanted - (dark[0] ?? 0)).toBeGreaterThanOrEqual(5); // 100 ms are six frames; two calls of the host lie between
    expect(wanted - (dark[0] ?? 0)).toBeLessThanOrEqual(10);
  });
});

describe('buildEngineProject', () => {
  it('writes a project whose plugin-build and plugin-metadata are recorded current', async () => {
    const root = temp.path;
    const demoText = fs.readFileSync(PROFUNDUM_DEMO, 'utf8');
    const project = await buildEngineProject(root, { demo: demoText });

    // The Profundum snapshot copy, its build pointing at the stub bundle (whose hash plugin-build.json carries).
    const original = readSnapshot(PROFUNDUM_SNAPSHOT);
    const written = readSnapshot(project.paths.snapshot);
    expect(written).toEqual({ ...original, build: { module: project.module,
      pluginVersion: original.build.pluginVersion, bundleSha256: bundleSha256(project.module) } });
    expect(project.snapshot).toEqual(written);
    const build: unknown = JSON.parse(fs.readFileSync(project.paths.pluginBuild, 'utf8'));
    expect(build).toEqual({ schemaVersion: 1, ...written.build });
    expect(fs.statSync(project.module).isDirectory()).toBe(true);

    expect(fs.readFileSync(project.paths.demo, 'utf8')).toBe(demoText);
    expect(project.paths.runConfiguration).toBeNull();
    expect(fs.existsSync(path.join(project.dir, 'run-configuration.json'))).toBe(false);
    expect(fs.statSync(project.hostExe).isFile()).toBe(true);
    expect(path.basename(project.hostExe)).toBe('krate_demo_host.exe');
    // The stub VST3 roots below the root (stubVst3Roots(root).overrides), never the real ones.
    expect(project.env).toMatchObject({
      LOCALAPPDATA: path.join(root, 'vst3-stubs', 'localappdata'),
      CommonProgramFiles: path.join(root, 'vst3-stubs', 'commonprogramfiles'),
      CommonProgramW6432: path.join(root, 'vst3-stubs', 'commonprogramfiles'),
      'CommonProgramFiles(x86)': path.join(root, 'vst3-stubs', 'commonprogramfiles-x86'),
    });

    const { lines } = await project.pm.status();
    for (const kind of ['plugin-build', 'plugin-metadata'] as const) {
      expect(lines.find((l) => l.kind === kind && l.key === undefined)?.state).toBe('current');
    }
    await expect(requireCurrentInputs(project.pm)).resolves.toBeUndefined();
    for (const p of [project.dir, project.module, project.hostExe, ...Object.values(project.paths)]) {
      if (p !== null) expect(path.relative(root, p).startsWith('..')).toBe(false);
    }
  });

  it('writes run-configuration.json, the given bundle files and the given snapshot', async () => {
    const root = temp.path;
    const runConfiguration = { schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
      capture: { videoSize: { width: 960, height: 600 } }, retries: 1, audibleWindowMs: 250 };
    const base = readSnapshot(PROFUNDUM_SNAPSHOT);
    const snapshot = { ...base, plugin: { ...base.plugin, name: 'Other' } };
    const project = await buildEngineProject(root, { demo: { title: 'not validated here' }, snapshot,
      runConfiguration, bundle: { 'Contents/x86_64-win/Other.vst3': 'a different stub\n' } });
    expect(project.paths.runConfiguration).toBe(path.join(project.dir, 'run-configuration.json'));
    expect(JSON.parse(fs.readFileSync(path.join(project.dir, 'run-configuration.json'), 'utf8'))).toEqual(runConfiguration);
    expect(fs.readFileSync(path.join(project.module, 'Contents', 'x86_64-win', 'Other.vst3'), 'utf8'))
      .toBe('a different stub\n');
    expect(readSnapshot(project.paths.snapshot).plugin.name).toBe('Other');
    expect(readSnapshot(project.paths.snapshot).build.bundleSha256).toBe(bundleSha256(project.module));
    expect(JSON.parse(fs.readFileSync(project.paths.demo, 'utf8'))).toEqual({ title: 'not validated here' });
    await expect(requireCurrentInputs(project.pm)).resolves.toBeUndefined();
  });
});
