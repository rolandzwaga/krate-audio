// The check of a finished video (specs/krate-demo-phase15/tasks.md T024; plan section 3.7 `checkVideo`; spec FR-053):
// a right answer passes, and one wrong fact at a time does not. The fake FFmpeg answers from the hand-made assembly;
// the cases of tests/assembly-real/ render and check real files.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import { checkVideo } from '../../src/assembly/check.ts';
import { WORK_DIR } from '../../src/assembly/constants.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { RenderContext } from '../../src/assembly/deps.ts';
import { AssemblyError } from '../../src/assembly/errors.ts';
import type { AssemblyErrorCode } from '../../src/assembly/errors.ts';
import type { ToolEnd } from '../../src/assembly/ffmpeg.ts';
import type { Assembly } from '../../src/assembly/index.ts';
import { systemClock } from '../../src/host/clock.ts';
import { writeAssemblyFolder } from '../helpers/assembly-files.ts';
import type { Draft } from '../helpers/assembly-files.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg, FakeFfmpegOptions, ProbeAnswer } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const VIDEO = 'video.mp4';

type Members = Readonly<Record<string, unknown>>;
type EditProbe = (answer: ProbeAnswer) => void;

const stream = (index: number, members: Members): EditProbe => (answer) => {
  Object.assign(answer.streams[index] ?? {}, members);
};
const chapter = (index: number, members: Members): EditProbe => (answer) => {
  Object.assign(answer.chapters[index] ?? {}, members);
};

/** An MP4 box: its size, its name, its content. */
function box(name: string, ...content: readonly Uint8Array[]): Uint8Array {
  const body = Buffer.concat(content);
  const size = Buffer.alloc(4);
  size.writeUInt32BE(8 + body.length);
  return Buffer.concat([size, Buffer.from(name, 'latin1'), body]);
}

describe('the check of a finished video (FR-053)', () => {
  const temp = useTempDir('krate-demo-p15-check-');

  interface Checked { readonly fake: FakeFfmpeg; readonly ctx: RenderContext; readonly result: Promise<void> }

  function check(options: FakeFfmpegOptions = {}, change?: (assembly: Draft<Assembly>) => void,
    video: string | Uint8Array = 'v'): Checked {
    const { projectDir, assembly } = writeAssemblyFolder(path.join(temp.path, 'project'), change);
    const work = path.join(projectDir, ...WORK_DIR.split('/'));
    fs.mkdirSync(work);
    fs.writeFileSync(path.join(work, VIDEO), video);
    const fake = fakeFfmpeg(options);
    const ctx: RenderContext = {
      run: fake.run, clock: systemClock, fs: nodeRenderFs, projectDir, work, env: { MARK: 'passed on' },
      tools: { ffmpeg: 'C:/tools/ffmpeg.exe', ffprobe: 'C:/tools/ffprobe.exe' }, signal: new AbortController().signal,
      onProgress: () => {
        throw new Error('the check is no part of the render\'s progress');
      },
    };
    return { fake, ctx, result: checkVideo(VIDEO, assembly, ctx) };
  }

  async function failure(result: Promise<void>, code: AssemblyErrorCode): Promise<string> {
    const error: unknown = await result.then(() => null, (reason: unknown) => reason);
    if (!(error instanceof AssemblyError)) throw new Error(`no AssemblyError but ${String(error)}`);
    expect(error.code, error.message).toBe(code);
    return error.message;
  }

  it('a right answer passes, after one probe and one full decode of local files only', async () => {
    const { fake, ctx, result } = check();
    await expect(result).resolves.toBeUndefined();

    expect(fake.calls.map(({ kind, exe }) => [kind, exe]))
      .toEqual([['probe', ctx.tools.ffprobe], ['full decode', ctx.tools.ffmpeg]]);
    for (const call of fake.calls) {
      expect(call).toMatchObject({ cwd: ctx.work, env: ctx.env });
      expect(call.signal).toBe(ctx.signal);
      expect(call.args.join(' ')).toContain('-protocol_whitelist file ');
      expect(call.args).toContain(VIDEO);
    }
    expect(fake.callsOf('full decode')[0]?.args).toEqual(expect.arrayContaining(['-xerror', '-progress']));
  });

  it('the expected values are the assembly\'s, not constants', async () => {
    await check({}, (a) => {
      Object.assign(a.format, { width: 1280, height: 720, frameRate: 30, videoCodec: 'hevc' });
      a.totalFrames = 135;
    }).result;
  });

  // The right video lasts 271 frames, 4.516667 s; one and a half frames are 0.025 s.
  it.each<[string, EditProbe, string, string]>([
    ['a missing audio stream', (a) => { a.streams.splice(1, 1); }, 'data, video', 'audio, data, video'],
    ['a second video stream', (a) => { a.streams.push({ ...a.streams[0] }); }, 'audio, data, video, video', 'audio, data, video'],
    ['a missing data stream', (a) => { a.streams.splice(2, 1); }, 'audio, video', 'audio, data, video'],
    ['another video codec', stream(0, { codec_name: 'hevc' }), 'hevc', 'h264'],
    ['another width', stream(0, { width: 1918 }), '1918', '1920'],
    ['another height', stream(0, { height: 1078 }), '1078', '1080'],
    ['another pixel format', stream(0, { pix_fmt: 'yuv444p' }), 'yuv444p', 'yuv420p'],
    ['another r_frame_rate', stream(0, { r_frame_rate: '30/1' }), '30/1', '60/1'],
    ['another avg_frame_rate', stream(0, { avg_frame_rate: '16200/271' }), '16200/271', '60/1'],
    ['another colour space', stream(0, { color_space: 'smpte170m' }), 'smpte170m', 'bt709'],
    ['a colour space that is not stated', stream(0, { color_space: undefined }), 'undefined', 'bt709'],
    ['another colour range', stream(0, { color_range: 'pc' }), 'pc', 'tv'],
    ['another audio codec', stream(1, { codec_name: 'mp3' }), 'mp3', 'aac'],
    ['another audio rate', stream(1, { sample_rate: '44100' }), '44100', '48000'],
    ['another number of audio channels', stream(1, { channels: 1 }), '1', '2'],
    ['a picture one and a half frames too long', stream(0, { duration: '4.541667' }), '4.541667', '4.516667'],
    ['a picture one and a half frames too short', stream(0, { duration: '4.491667' }), '4.491667', '4.516667'],
    ['a sound one and a half frames too long', stream(1, { duration: '4.541667' }), '4.541667', '4.516667'],
    ['a sound one and a half frames too short', stream(1, { duration: '4.491667' }), '4.491667', '4.516667'],
    ['a duration that is not stated', stream(1, { duration: undefined }), 'undefined', '4.516667'],
    ['a missing chapter', (a) => { a.chapters.pop(); }, '1', '2'],
    ['a changed chapter title', chapter(1, { tags: { title: 'The envelop' } }), '"The envelop"', '"The envelope"'],
    ['a chapter without a title', chapter(1, { tags: undefined }), 'undefined', '"The envelope"'],
    ['a chapter start 2 ms off', chapter(1, { start_time: '2.718000' }), '2.718000', '2.716000'],
    ['a chapter end 2 ms off', chapter(0, { end_time: '2.714000' }), '2.714000', '2.716000'],
  ])('%s fails the check, and nothing is decoded', async (_name, editProbe, measured, expected) => {
    const { fake, result } = check({ editProbe });
    const [headline, ...wrong] = (await failure(result, 'check_failed')).split('\n');
    expect(headline).toContain(VIDEO);
    expect(wrong).toHaveLength(1); // one wrong fact is one line
    expect(wrong[0]).toContain(` is ${measured}, expected ${expected}`);
    expect(fake.callsOf('full decode')).toEqual([]);
  });

  it('every wrong fact is in the message', async () => {
    const message = await failure(check({ editProbe: (a) => {
      stream(0, { width: 1918 })(a);
      stream(1, { sample_rate: '44100' })(a);
      chapter(1, { tags: { title: 'Other' } })(a);
    } }).result, 'check_failed');
    for (const measured of ['1918', '44100', '"Other"']) expect(message).toContain(measured);
  });

  it('a chapter time 1 ms off passes', async () => {
    await check({ editProbe: (a) => {
      chapter(0, { end_time: '2.717000' })(a);
      chapter(1, { start_time: '2.715000' })(a);
    } }).result;
  });

  it('a duration half a frame off passes: 2016 ms at 30 fps', async () => {
    let durations: unknown[] = [];
    await check({ editProbe: (a) => {
      durations = a.streams.slice(0, 2).map((s) => s['duration']);
    } }, (a) => {
      a.format.frameRate = 30;
      a.totalFrames = 60;
      a.audio.totalSamples = 96_768;
      a.chapters = [{ title: 'The only one', startMs: 0, endMs: 2016 }];
    }).result;
    expect(durations).toEqual(['2.000000', '2.016000']);
  });

  // specs/krate-demo-phase22/plan.md section 3.8; FR-051.
  describe('the boxes of the file', () => {
    const media = box('mdat', Buffer.from('media'));
    const plain = box('trak', box('mdia'));
    const edited = box('trak', box('edts', box('elst')), box('mdia'));
    const withoutEditList = (a: Draft<Assembly>): void => {
      a.format.editList = false;
    };

    it('without an edit list and with the index first, the file passes `editList: false`', async () => {
      const { fake, result } = check({}, withoutEditList, Buffer.concat([box('moov', plain, plain), media]));
      await expect(result).resolves.toBeUndefined();
      expect(fake.callsOf('full decode')).toHaveLength(1);
    });

    it.each<[string, readonly Uint8Array[], string]>([
      ['one edit list', [box('moov', plain, edited), media], 'the number of edit lists is 1, expected 0'],
      ['a late index', [media, box('moov', plain, plain)],
        'the index is after the media data, expected before the media data'],
    ])('%s fails `editList: false`, and nothing is decoded', async (_name, parts, line) => {
      const { fake, result } = check({}, withoutEditList, Buffer.concat(parts));
      const [headline, ...wrong] = (await failure(result, 'check_failed')).split('\n');
      expect(headline).toContain(VIDEO);
      expect(wrong).toEqual([line]);
      expect(fake.callsOf('full decode')).toEqual([]);
    });

    it('they are in the message together with the other wrong facts', async () => {
      const message = await failure(check({ editProbe: stream(0, { width: 1918 }) }, withoutEditList,
        Buffer.concat([media, box('moov', edited, edited)])).result, 'check_failed');
      expect(message.split('\n').slice(1)).toEqual(['the width is 1918, expected 1920',
        'the number of edit lists is 2, expected 0', 'the index is after the media data, expected before the media data']);
    });

    it('a file whose boxes cannot be read fails `editList: false`', async () => {
      expect(await failure(check({}, withoutEditList).result, 'check_failed')).toContain(VIDEO);
    });

    it.each<[string, string | Uint8Array]>([
      ['judged', Buffer.concat([media, box('moov', edited, edited)])], ['read', 'no boxes at all'],
    ])('they are not %s by default', async (_name, video) => {
      await expect(check({}, undefined, video).result).resolves.toBeUndefined();
    });
  });

  it.each<[string, Partial<ToolEnd>, string]>([
    ['that exits 1', { exitCode: 1, lastFrame: 271 }, ' is 1, expected 0'],
    ['with one line on the error stream', { stderrTail: '[h264 @ 0] error while decoding MB 3 4\r\n' },
      ' is [h264 @ 0] error while decoding MB 3 4, expected none'],
    ['of one frame fewer', { lastFrame: 270 }, ' is 270, expected 271'],
    ['of no frame', { lastFrame: null }, ' is null, expected 271'],
  ])('a full decode %s fails the check', async (_name, end, text) => {
    const [, ...wrong] = (await failure(check({ on: { 'full decode': () => end } }).result, 'check_failed')).split('\n');
    expect(wrong).toHaveLength(1);
    expect(wrong[0]).toContain(text);
  });

  it.each(['', 'no JSON', 'null'])('an ffprobe text that is no JSON object is tool_failed: "%s"', async (stdout) => {
    expect(await failure(check({ on: { probe: () => ({ stdout }) } }).result, 'tool_failed')).toContain('ffprobe');
  });

  it('an ffprobe that fails is tool_failed, with its last lines', async () => {
    const end = { exitCode: 1, stderrTail: 'moov atom not found\r\n' };
    expect(await failure(check({ on: { probe: () => end } }).result, 'tool_failed')).toContain('moov atom not found');
  });

  describe.each(['probe', 'full decode'] as const)('the %s', (kind) => {
    it.each([['stalled', 'stalled'], ['stopped', 'stopped'], ['not_started', 'tool_failed']] as const)(
      'that ended as %s rejects with %s', async (ended, code) => {
        await failure(check({ on: { [kind]: () => ({ ended }) } }).result, code);
      });
  });
});
