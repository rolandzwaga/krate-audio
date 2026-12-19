// The fake capture tools the controller cases drive (specs/krate-demo-phase9/tasks.md T035; plan section 7.2
// "Helpers"). The PowerShell answers are read back through the production `win32-query.ts`, so the fake prints the
// exact JSON form its scripts print (T017); the FFmpeg answers are the dev box's `ffmpeg -hide_banner -h
// filter=ddagrab` and `-version` text.

import { describe, expect, it } from 'vitest';

import { DDAGRAB_OPTIONS } from '../../src/capture/ffmpeg-recorder.ts';
import type { StreamFacts } from '../../src/capture/seams.ts';
import {
  listOutputs,
  measureWindow,
  notificationState,
  primaryOutputIndex,
} from '../../src/capture/win32-query.ts';
import {
  FFMPEG_VERSION_LINE,
  FFPROBE_VERSION_LINE,
  fakeFrameSource,
  fakeMediaProbe,
  fakeToolRunner,
} from '../helpers/fake-capture-tools.ts';

const FFMPEG = 'C:\\tools\\ffmpeg\\bin\\ffmpeg.exe';
const FFPROBE = 'C:\\tools\\ffmpeg\\bin\\ffprobe.exe';
const ENV: NodeJS.ProcessEnv = { PATH: 'C:\\tools\\ffmpeg\\bin', SystemRoot: 'C:\\Windows' };
const TITLE = 'Krate Demo Fixture: editor 7f3a';
const OPTS = { env: ENV, timeoutMs: 5000 };

const firstLine = (text: string): string => text.split(/\r?\n/u)[0] ?? '';

/** The option names a help text lists as option lines (three spaces, the name, then the `<type>` column). */
function optionLines(help: string): string[] {
  return help.split(/\r?\n/u).flatMap((line) => {
    const m = /^ {3}(\w+) +</u.exec(line);
    return m?.[1] === undefined ? [] : [m[1]];
  });
}

describe('fake ToolRunner: FFmpeg', () => {
  it('answers -hide_banner -h filter=ddagrab with every recorder option by default', async () => {
    const tools = fakeToolRunner();
    const r = await tools.run(FFMPEG, ['-hide_banner', '-h', 'filter=ddagrab'], OPTS);
    expect(r.status).toBe(0);
    expect(r.error).toBeUndefined();
    expect(firstLine(r.stdout)).toBe('Filter ddagrab');
    const listed = optionLines(r.stdout);
    for (const option of DDAGRAB_OPTIONS) expect(listed).toContain(option);
    expect(listed).toContain('dup_frames');
    expect(tools.calls.map((c) => c.kind)).toEqual(['ddagrabHelp']);
  });

  it('lists exactly the configured options', async () => {
    const options = DDAGRAB_OPTIONS.filter((o) => o !== 'offset_x');
    const tools = fakeToolRunner({ ddagrab: { options } });
    const r = await tools.run(FFMPEG, ['-hide_banner', '-h', 'filter=ddagrab'], OPTS);
    expect(r.status).toBe(0);
    expect(optionLines(r.stdout)).toEqual([...options]);
    expect(r.stdout).not.toMatch(/^ {3}offset_x /mu);
    expect(r.stdout).not.toMatch(/^ {3}dup_frames /mu);
  });

  it('prints no Filter ddagrab line for a build without the filter, and fails or times out on request', async () => {
    const absent = await fakeToolRunner({ ddagrab: { present: false } })
      .run(FFMPEG, ['-hide_banner', '-h', 'filter=ddagrab'], OPTS);
    expect(absent.status).toBe(0);
    expect(absent.stdout).not.toContain('Filter ddagrab');
    expect(absent.stdout).toContain("Unknown filter 'ddagrab'.");

    const failed = await fakeToolRunner({ ddagrab: { fault: 'fail' } })
      .run(FFMPEG, ['-hide_banner', '-h', 'filter=ddagrab'], OPTS);
    expect(failed.status).not.toBe(0);
    expect(failed.status).not.toBeNull();

    const timedOut = await fakeToolRunner({ ddagrab: { fault: 'timeout' } })
      .run(FFMPEG, ['-hide_banner', '-h', 'filter=ddagrab'], OPTS);
    expect(timedOut.status).toBeNull();
    expect(timedOut.error).toBe('killed by SIGTERM (timeout 5000 ms)');
  });

  it('answers -version of both tools with their own first line, with or without -hide_banner', async () => {
    const tools = fakeToolRunner();
    const ffmpeg = await tools.run(FFMPEG, ['-version'], OPTS);
    const ffprobe = await tools.run(FFPROBE, ['-hide_banner', '-version'], OPTS);
    expect(ffmpeg.status).toBe(0);
    expect(firstLine(ffmpeg.stdout)).toBe(FFMPEG_VERSION_LINE);
    expect(FFMPEG_VERSION_LINE).toMatch(/^ffmpeg version 9\.1-full_build-www\.gyan\.dev /u);
    expect(firstLine(ffprobe.stdout)).toBe(FFPROBE_VERSION_LINE);
    expect(FFPROBE_VERSION_LINE).toMatch(/^ffprobe version 9\.1-full_build-www\.gyan\.dev /u);
    expect(tools.calls.map((c) => c.kind)).toEqual(['ffmpegVersion', 'ffprobeVersion']);

    const custom = fakeToolRunner({ versions: { ffprobe: { firstLine: 'ffprobe version 10.0 Copyright' } } });
    expect(firstLine((await custom.run(FFPROBE, ['-version'], OPTS)).stdout)).toBe('ffprobe version 10.0 Copyright');
    const broken = fakeToolRunner({ versions: { ffmpeg: 'fail' } });
    expect((await broken.run(FFMPEG, ['-version'], OPTS)).status).toBe(1);
  });

  it('records an unscripted invocation and answers it with a failure', async () => {
    const tools = fakeToolRunner();
    const r = await tools.run(FFPROBE, ['-h', 'filter=ddagrab'], OPTS);
    expect(r.status).toBe(1);
    expect(r.stderr).toContain('unscripted');
    expect(tools.calls[0]?.kind).toBe('unscripted');
    expect(tools.unscripted()).toHaveLength(1);
  });
});

describe('fake ToolRunner: the PowerShell queries in win32-query.ts form', () => {
  it('a found window reads back through measureWindow, one rectangle per call', async () => {
    const tools = fakeToolRunner({
      windows: {
        [TITLE]: [
          { found: true, client: { x: 100, y: 120, w: 960, h: 600 } },
          { found: true, client: { x: 140, y: 120, w: 960, h: 600 } },
        ],
      },
    });
    const start = await measureWindow(tools.run, ENV, TITLE);
    const finish = await measureWindow(tools.run, ENV, TITLE);
    const later = await measureWindow(tools.run, ENV, TITLE);
    expect(start).toEqual({
      found: true,
      matches: 1,
      client: { x: 100, y: 120, w: 960, h: 600 },
      primary: { left: 0, top: 0, right: 1920, bottom: 1080 },
      onPrimary: true,
      dxgiPrimaryOutput: 0,
      dpi: 96,
    });
    expect(finish.client).toEqual({ x: 140, y: 120, w: 960, h: 600 });
    expect(later.client).toEqual({ x: 140, y: 120, w: 960, h: 600 }); // the last answer repeats
    expect(tools.measurementsOf(TITLE)).toBe(3);
    expect(tools.measurementsOf('another title')).toBe(0);
  });

  it('prints the measure script JSON members in the script order', async () => {
    const tools = fakeToolRunner({ windows: { [TITLE]: { found: true, client: { x: 1, y: 2, w: 3, h: 4 } } } });
    await measureWindow(tools.run, ENV, TITLE);
    const call = tools.calls[0];
    expect(call?.kind).toBe('measureWindow');
    expect(call?.title).toBe(TITLE);
    const printed = tools.answers[0]?.stdout ?? '';
    expect(Object.keys(JSON.parse(printed) as object)).toEqual(
      ['found', 'matches', 'client', 'primary', 'windowOnPrimaryMonitor', 'dpi', 'dxgiPrimaryOutput']);
  });

  it('not found, ambiguous, off-primary, DXGI output 1, failure and timeout', async () => {
    const tools = fakeToolRunner({
      primaryOutput: 1,
      windows: {
        gone: { found: false },
        twice: { found: true, matches: 2, client: { x: 0, y: 0, w: 640, h: 400 } },
        off: { found: true, client: { x: 1900, y: 0, w: 640, h: 400 }, windowOnPrimaryMonitor: false },
        broken: 'fail',
        slow: 'timeout',
      },
    });
    expect(await measureWindow(tools.run, ENV, 'gone')).toEqual({ found: false, matches: 0 });
    expect(await measureWindow(tools.run, ENV, 'unknown title')).toEqual({ found: false, matches: 0 });
    const twice = await measureWindow(tools.run, ENV, 'twice');
    expect(twice.found).toBe(true);
    expect(twice.matches).toBe(2);
    expect(twice.dxgiPrimaryOutput).toBe(1);
    expect((await measureWindow(tools.run, ENV, 'off')).onPrimary).toBe(false);
    expect(await measureWindow(tools.run, ENV, 'broken')).toEqual({ found: false, matches: 0 });
    expect(await measureWindow(tools.run, ENV, 'slow')).toEqual({ found: false, matches: 0 });
    const statuses = tools.answers.slice(-2).map((a) => a.status);
    expect(statuses).toEqual([1, null]);
  });

  it('the primary output index, a null index and a failure', async () => {
    expect(await primaryOutputIndex(fakeToolRunner().run, ENV)).toBe(0);
    expect(await primaryOutputIndex(fakeToolRunner({ primaryOutput: 2 }).run, ENV)).toBe(2);
    expect(await primaryOutputIndex(fakeToolRunner({ primaryOutput: null }).run, ENV)).toBeNull();
    expect(await primaryOutputIndex(fakeToolRunner({ primaryOutput: 'fail' }).run, ENV)).toBeNull();
    const tools = fakeToolRunner();
    await primaryOutputIndex(tools.run, ENV);
    expect(tools.calls[0]?.kind).toBe('primaryOutputIndex');
  });

  it('the notification state by name, by code, failure and timeout', async () => {
    expect(await notificationState(fakeToolRunner().run, ENV)).toBe('QUNS_QUIET_TIME');
    expect(await notificationState(fakeToolRunner({ notification: 'QUNS_ACCEPTS_NOTIFICATIONS' }).run, ENV))
      .toBe('QUNS_ACCEPTS_NOTIFICATIONS');
    expect(await notificationState(fakeToolRunner({ notification: 1 }).run, ENV)).toBe('QUNS_NOT_PRESENT');
    expect(await notificationState(fakeToolRunner({ notification: 8 }).run, ENV)).toBe('unknown');
    expect(await notificationState(fakeToolRunner({ notification: 'fail' }).run, ENV)).toBe('unknown');
    const slow = fakeToolRunner({ notification: 'timeout' });
    expect(await notificationState(slow.run, ENV)).toBe('unknown');
    expect(slow.calls[0]?.kind).toBe('notificationState');
    expect(slow.answers[0]?.error).toBe('killed by SIGTERM (timeout 30000 ms)');
  });

  it('the outputs list', async () => {
    const tools = fakeToolRunner();
    expect(await listOutputs(tools.run, ENV)).toEqual([
      { index: 0, deviceName: '\\\\.\\DISPLAY1', width: 1920, height: 1080, primary: true },
    ]);
    expect(tools.calls[0]?.kind).toBe('outputs');
    expect(await listOutputs(fakeToolRunner({ outputs: 'fail' }).run, ENV)).toEqual([]);
  });

  it('records exe, args and env keys of every invocation, never the env values', async () => {
    const tools = fakeToolRunner();
    await measureWindow(tools.run, { ...ENV, SECRET: 'value' }, TITLE);
    const call = tools.calls[0];
    expect(call?.exe).toBe('powershell.exe');
    expect(call?.args[4]).toBe('-EncodedCommand');
    expect(call?.envKeys).toEqual(['KRATE_DEMO_WINDOW_TITLE', 'PATH', 'SECRET', 'SystemRoot']);
    expect(JSON.stringify(call)).not.toContain('value');
    expect(call?.timeoutMs).toBe(30_000);
  });
});

const FACTS: StreamFacts = {
  codecName: 'h264', pixFmt: 'yuv444p', width: 4, height: 2, avgFrameRate: '60/1', nbReadFrames: 3,
  durationSeconds: 0.05, videoStreams: 1,
};

describe('fake MediaProbe', () => {
  it('returns the given facts and timestamps and records each call', async () => {
    const probe = fakeMediaProbe({ facts: FACTS, timesMs: [0, 16.667, 33.333] });
    const media = probe.seam(FFPROBE);
    expect(await media.streamFacts('C:/tmp/take.mkv')).toEqual(FACTS);
    expect(await media.frameTimesMs('C:/tmp/take.mkv')).toEqual([0, 16.667, 33.333]);
    expect(probe.calls).toEqual([
      { exe: FFPROBE, method: 'streamFacts', video: 'C:/tmp/take.mkv' },
      { exe: FFPROBE, method: 'frameTimesMs', video: 'C:/tmp/take.mkv' },
    ]);
  });

  it('fails each query on request, naming the video', async () => {
    const media = fakeMediaProbe({ facts: 'fail', timesMs: 'fail' }).seam(FFPROBE);
    await expect(media.streamFacts('C:/tmp/a.mkv')).rejects.toThrow(/C:\/tmp\/a\.mkv/u);
    await expect(media.frameTimesMs('C:/tmp/a.mkv')).rejects.toThrow(/C:\/tmp\/a\.mkv/u);
  });

  it('answers per video when given a function', async () => {
    const media = fakeMediaProbe((video) => ({ facts: { ...FACTS, nbReadFrames: video.length }, timesMs: [] }))
      .seam(FFPROBE);
    expect((await media.streamFacts('abc')).nbReadFrames).toBe(3);
  });
});

async function collect(source: AsyncIterable<Uint8Array>): Promise<Uint8Array[]> {
  const out: Uint8Array[] = [];
  for await (const frame of source) out.push(frame);
  return out;
}

describe('fake FrameSource', () => {
  const frames = [new Uint8Array(8).fill(16), new Uint8Array(8).fill(126), new Uint8Array(8).fill(235)];

  it('yields the given frames as copies and records the call', async () => {
    const fake = fakeFrameSource({ frames });
    const got = await collect(fake.seam(FFMPEG).frames('C:/tmp/take.mkv', { width: 4, height: 2 }));
    expect(got).toEqual(frames);
    expect(got[0]).not.toBe(frames[0]);
    expect(fake.calls).toEqual([{ exe: FFMPEG, video: 'C:/tmp/take.mkv', size: { width: 4, height: 2 } }]);
    expect(fake.openDecodes()).toBe(0);
  });

  it('can yield one frame fewer than the probe has timestamps', async () => {
    const probe = fakeMediaProbe({ facts: FACTS, timesMs: [0, 16.667, 33.333] }).seam(FFPROBE);
    const source = fakeFrameSource({ frames, withholdLast: true }).seam(FFMPEG);
    const times = await probe.frameTimesMs('v');
    const got = await collect(source.frames('v', { width: 4, height: 2 }));
    expect(got).toHaveLength(times.length - 1);
    expect(got).toEqual(frames.slice(0, 2));
  });

  it('fails like a decode on a frame of the wrong size', async () => {
    const source = fakeFrameSource({ frames }).seam(FFMPEG);
    await expect(collect(source.frames('v', { width: 4, height: 4 }))).rejects.toThrow(/decode of v failed/u);
  });

  it('counts a decode the consumer left early as closed, and one still being read as open', async () => {
    const fake = fakeFrameSource({ frames });
    const iterator = fake.seam(FFMPEG).frames('v', { width: 4, height: 2 })[Symbol.asyncIterator]();
    await iterator.next();
    expect(fake.openDecodes()).toBe(1);
    await iterator.return?.();
    expect(fake.openDecodes()).toBe(0);
  });
});
