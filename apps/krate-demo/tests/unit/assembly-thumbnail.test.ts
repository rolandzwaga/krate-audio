// The thumbnail of a published video: its plan and its render on the fake FFmpeg (specs/krate-demo-phase22/spec.md
// FR-060 to FR-063; plan section 3.8; tasks.md T054). The real FFmpeg is SC-025 (tests/assembly-real/).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { WORK_DIR } from '../../src/assembly/constants.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { RenderDeps } from '../../src/assembly/deps.ts';
import { AssemblyError } from '../../src/assembly/errors.ts';
import type { AssemblyErrorCode } from '../../src/assembly/errors.ts';
import type { Size, ThumbnailJob, ThumbnailPlan } from '../../src/assembly/index.ts';
import { fitWhole } from '../../src/assembly/layout.ts';
import { planThumbnail, renderThumbnail } from '../../src/assembly/thumbnail.ts';
import { frameAt } from '../../src/assembly/timeline.ts';
import { systemClock } from '../../src/host/clock.ts';
import { ASSEMBLY_PATH, writeAssemblyFolder } from '../helpers/assembly-files.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg, FakeFfmpegOptions } from '../helpers/fake-ffmpeg.ts';
import { inputFromParts } from '../helpers/random-fit.ts';
import type { InputPart } from '../helpers/random-fit.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const FULL_HD: Size = { width: 1920, height: 1080 };
const PORTRAIT: Size = { width: 1080, height: 1920 };
const SQUARE: Size = { width: 1080, height: 1080 };
/** Every size that a preset may have. */
const CANVASES: readonly Size[] = [
  { width: 1280, height: 720 }, FULL_HD, { width: 2560, height: 1440 }, PORTRAIT, SQUARE,
];
const EDITORS: readonly Size[] = [
  { width: 960, height: 600 }, { width: 1100, height: 760 }, { width: 1280, height: 800 }, { width: 940, height: 608 },
  { width: 800, height: 1035 }, { width: 1000, height: 830 }, { width: 500, height: 300 },
];
const SECOND = 48_000;

function planOf(parts: readonly InputPart[], canvas: Size = FULL_HD, title = 'The demonstration'): ThumbnailPlan {
  const input = inputFromParts(parts, 700, { settings: { output: { size: canvas, frameRate: 30, codec: 'h264' } } });
  return planThumbnail({ ...input, demo: { ...input.demo, title } });
}

describe('the frame (FR-061)', () => {
  it('is the middle of the longest content, the first of two equally long ones', () => {
    const plan = planOf([
      { contentSamples: SECOND }, { contentSamples: 3 * SECOND }, { contentSamples: 3 * SECOND }, { contentSamples: 2 * SECOND },
    ]);
    expect(plan.source).toEqual({
      path: 'media/segments/segment-2/screen-recording.mkv', sha256: (2001).toString(16).padStart(64, '0'),
    });
    expect(plan).toMatchObject({ sourceFrame: 210, sourceFrameRate: 60 }); // 2000 ms before the content, 1500 in it
  });

  it('a hold does not make a segment longer', () => {
    const plan = planOf([
      { contentSamples: SECOND, holds: [[SECOND, 9000]], voiceMs: 9500 }, { contentSamples: 2 * SECOND },
    ]);
    expect(plan.source.path).toBe('media/segments/segment-2/screen-recording.mkv');
  });

  it.each([[60, 198], [30, 99]])('at %i frames per second, with a latency', (frameRate, expected) => {
    const plan = planOf([{ contentSamples: 3 * SECOND, frameRate, preRollOffsetMs: -198.19 }]);
    expect(plan).toMatchObject({ sourceFrame: expected, sourceFrameRate: frameRate });
    expect(plan.sourceFrame).toBe(frameAt(2000 - 198.19 + 3000 / 2, frameRate));
  });

  it('a content of one frame gives that frame', () => {
    // The middle, 2008.5 ms, is nearest to frame 121, which comes after the content.
    expect(planOf([{ contentSamples: 816 }]).sourceFrame).toBe(120);
  });
});

/** Words of 18 characters, so each has its own line on an upright canvas. */
const eighteens = (count: number): string => Array.from({ length: count }, () => 'W'.repeat(18)).join(' ');
/** 128 characters each. */
const LONG_TITLES = [
  'the filter opens slowly while its envelope follows and the low voice comes back again. '.repeat(2).slice(0, 128),
  'W'.repeat(128),
  `${'W'.repeat(13)} `.repeat(10).slice(0, 128),
];

describe('the title (FR-062)', () => {
  const titleOf = (title: string, canvas: Size) => planOf([{ contentSamples: SECOND }], canvas, title).title;

  it.each<readonly [string, Size, string, number, readonly string[]]>([
    ['2 lines of 24', FULL_HD, 'Sixteen small steps make one very long slow tone.', 96,
      ['Sixteen small steps make', 'one very long slow tone.']],
    ['one character more', FULL_HD, 'Sixteen small steps make one very long slow tones.', 64,
      ['Sixteen small steps make one very', 'long slow tones.']],
    ['2 lines of 24 only with a word cut', FULL_HD, `${'a'.repeat(15)} ${'b'.repeat(15)} ${'c'.repeat(14)}`, 64,
      [`${'a'.repeat(15)} ${'b'.repeat(15)}`, 'c'.repeat(14)]],
    ['6 lines of 18', PORTRAIT, eighteens(6), 72, eighteens(6).split(' ')],
    ['7 lines of 18', PORTRAIT, eighteens(7).slice(0, 128), 48, eighteens(7).slice(0, 128).split(' ')],
    ['3 lines of 18', SQUARE, eighteens(3), 72, eighteens(3).split(' ')],
    ['4 lines of 18', SQUARE, eighteens(4), 48, eighteens(4).split(' ')],
    ['5 lines of 27', SQUARE, 'W'.repeat(128), 48, [...Array.from({ length: 4 }, () => 'W'.repeat(27)), 'W'.repeat(20)]],
  ])('%s', (_name, canvas, title, size, lines) => {
    expect(titleOf(title, canvas)).toEqual({
      role: 'opening_title', size, x: canvas.width / 2, y: canvas.height / 8, lines, fromFrame: 0, toFrame: 1, fadeMs: 0,
    });
  });

  it('the sizes follow the canvas', () => {
    expect(titleOf('Short', { width: 1280, height: 720 })).toMatchObject({ size: 64, x: 640, y: 90 });
    expect(titleOf('Short', { width: 2560, height: 1440 })).toMatchObject({ size: 128, x: 1280, y: 180 });
  });

  it.each(CANVASES)('128 characters fit whole on $width x $height', (canvas) => {
    for (const title of LONG_TITLES) {
      const { lines = [], size = NaN } = titleOf(title, canvas) ?? {};
      expect(lines.length * size, title).toBeLessThanOrEqual(canvas.height / 4);
      let at = 0;
      for (const line of lines) {
        expect(title.slice(at, at + line.length)).toBe(line);
        at += line.length;
        if (title[at] === ' ') at += 1;
      }
      expect(at, title).toBe(title.length);
    }
  });

  it('is cleaned, and an empty one is null', () => {
    expect(titleOf('  A\u0007 low\n\nvoice ', FULL_HD)?.lines).toEqual(['A low voice']);
    expect(titleOf(' \n\u0007 ', FULL_HD)).toBeNull();
  });
});

describe('the picture (FR-060, FR-062)', () => {
  it.each<readonly [Size, readonly [number, number, number, number]]>([
    [{ width: 1280, height: 720 }, [208, 180, 864, 540]],
    [FULL_HD, [480, 374, 960, 600]],
    [{ width: 2560, height: 1440 }, [560, 450, 1440, 900]],
    [PORTRAIT, [60, 900, 960, 600]],
    [SQUARE, [60, 374, 960, 600]],
  ])('960 x 600 on %o', (canvas, [x, y, width, height]) => {
    const plan = planOf([{ contentSamples: SECOND }], canvas);
    expect(plan).toMatchObject({ canvas, background: '#141414', font: 'Segoe UI' });
    expect(plan.placement).toEqual({ x, y, width, height });
  });

  it.each(CANVASES)('is whole, centred in the lower three quarters and clear of the title on $width x $height', (canvas) => {
    const top = canvas.height / 4;
    for (const videoSize of EDITORS) {
      for (const text of LONG_TITLES) {
        const { placement: { x, y, width, height }, title } = planOf([{ contentSamples: SECOND, videoSize }], canvas, text);
        expect({ width, height }).toEqual(fitWhole(videoSize, { width: canvas.width, height: (canvas.height * 3) / 4 }));
        expect([x, y, width, height].every((v) => v % 2 === 0)).toBe(true);
        // Equal on both sides, or 2 px more on the right and below.
        expect([0, 2]).toContain(canvas.width - width - 2 * x);
        expect([0, 2]).toContain(canvas.height - height - y - (y - top));
        expect(y).toBeGreaterThanOrEqual(top);
        if (title === null) throw new Error('no title');
        // A line is as high as its font size, and one em, 0.75 of it, wide for each character.
        expect(title.y + (title.lines.length * title.size) / 2).toBeLessThanOrEqual(y);
        expect(title.y - (title.lines.length * title.size) / 2).toBeGreaterThanOrEqual(0);
        expect(Math.max(...title.lines.map((line) => line.length)) * 0.75 * title.size).toBeLessThanOrEqual(canvas.width);
      }
    }
  });
});

const OUTPUT = 'publish/.work/thumbnail.jpg';
const PICTURE = 'media/segments/cutoff/screen-recording.mkv';
const GRAPH_START = '[0:v]fps=60:start_time=0:round=near,trim=start_frame=75:end_frame=76,setpts=0,'
  + 'scale=960:600:flags=lanczos:in_color_matrix=bt601:in_range=tv:out_color_matrix=bt601:out_range=tv,format=yuv420p,'
  + 'pad=1080:1920:60:900:color=0x141414,setsar=1,';
const GRAPH_END = 'scale=in_range=tv:out_range=pc:in_color_matrix=bt601:out_color_matrix=bt601,format=yuvj420p[v]\n';

describe('renderThumbnail (FR-063)', () => {
  const temp = useTempDir('krate-demo-p22-thumbnail-');

  interface Folder { readonly projectDir: string; readonly plan: ThumbnailPlan; readonly at: (relative: string) => string }

  function folder(): Folder {
    const { projectDir, assembly } = writeAssemblyFolder(path.join(temp.path, 'project'));
    const at = (relative: string): string => path.join(projectDir, relative);
    fs.rmSync(at(ASSEMBLY_PATH)); // the plan is enough
    fs.mkdirSync(path.dirname(at(OUTPUT)), { recursive: true });
    const source = assembly.files.find((file) => file.path === PICTURE);
    if (source === undefined) throw new Error(`no ${PICTURE}`);
    const plan: ThumbnailPlan = {
      source, sourceFrameRate: 60, sourceFrame: 75, canvas: PORTRAIT, placement: { x: 60, y: 900, width: 960, height: 600 },
      title: { role: 'opening_title', size: 72, x: 540, y: 240, lines: ['Two sounds from', 'one oscillator'],
        fromFrame: 0, toFrame: 1, fadeMs: 0 },
      background: '#141414', font: 'Segoe UI',
    };
    return { projectDir, plan, at };
  }

  function render({ projectDir, plan }: Folder, fake: FakeFfmpeg, more: Partial<ThumbnailJob & RenderDeps> = {}): Promise<void> {
    const { run = fake.run, clock = systemClock, fs: files = nodeRenderFs, ...job } = more;
    return renderThumbnail({
      projectDir, plan, outputPath: OUTPUT, env: { MARK: 'passed on' },
      tools: { ffmpeg: 'C:/tools/ffmpeg.exe', ffprobe: 'C:/tools/ffprobe.exe' }, signal: new AbortController().signal, ...job,
    }, { run, clock, fs: files });
  }

  /** The render fails with this code, and neither a thumbnail nor a work folder is left. Gives the message. */
  async function failure(project: Folder, code: AssemblyErrorCode, result: Promise<void>): Promise<string> {
    const error: unknown = await result.then(() => null, (reason: unknown) => reason);
    if (!(error instanceof AssemblyError)) throw new Error(`no AssemblyError but ${String(error)}`);
    expect(error.code, error.message).toBe(code);
    expect(fs.existsSync(project.at(OUTPUT))).toBe(false);
    expect(fs.existsSync(project.at(WORK_DIR))).toBe(false);
    return error.message;
  }

  /** Renders, and keeps the files that the work folder holds when FFmpeg starts. */
  async function traced(project: Folder, plan: ThumbnailPlan) {
    const texts = new Map<string, string>();
    const fake = fakeFfmpeg({ on: { thumbnail: ({ cwd }) => {
      for (const name of fs.readdirSync(cwd)) texts.set(name, fs.readFileSync(path.join(cwd, name), 'utf8'));
      return undefined;
    } } });
    await render(project, fake, { plan });
    return { texts, fake };
  }

  it('makes, probes and decodes the picture with the calls of the plan', async () => {
    const project = folder();
    const stale = path.join(project.at(WORK_DIR), 'video.mp4');
    fs.mkdirSync(path.dirname(stale), { recursive: true });
    fs.writeFileSync(stale, 'of a process that died');
    const { texts, fake } = await traced(project, project.plan);

    const here = { cwd: project.at(WORK_DIR), env: { MARK: 'passed on' } };
    const ffmpeg = 'C:/tools/ffmpeg.exe';
    expect(fake.calls).toMatchObject([
      { ...here, kind: 'thumbnail', exe: ffmpeg, args: ['-hide_banner', '-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1',
        '-protocol_whitelist', 'file', '-f', 'matroska', '-i', `../../${PICTURE}`, '-/filter_complex', 'graph.txt', '-map', '[v]',
        '-frames:v', '1', '-c:v', 'mjpeg', '-q:v', '2', '-f', 'image2', '-update', '1', 'thumbnail.jpg'] },
      { ...here, kind: 'thumbnail probe', exe: 'C:/tools/ffprobe.exe', args: ['-v', 'error', '-protocol_whitelist', 'file',
        '-f', 'image2', '-show_streams', '-of', 'json', 'thumbnail.jpg'] },
      { ...here, kind: 'thumbnail decode', exe: ffmpeg, args: ['-hide_banner', '-nostdin', '-v', 'error', '-xerror',
        '-progress', 'pipe:1', '-protocol_whitelist', 'file', '-f', 'image2', '-i', 'thumbnail.jpg', '-f', 'null', '-'] },
    ]);
    expect([...texts.keys()].sort()).toEqual(['graph.txt', 'text.ass']);
    expect(texts.get('graph.txt')).toBe(`${GRAPH_START}ass=filename=text.ass,${GRAPH_END}`);
    expect(texts.get('text.ass')).toContain('PlayResX: 1080\nPlayResY: 1920\n');
    expect(texts.get('text.ass')).toContain(
      'Dialogue: 0,0:00:00.00,0:00:00.01,opening_title,,0,0,0,,{\\an5\\pos(540,240)}Two sounds from\\None oscillator');

    expect(fs.readFileSync(project.at(OUTPUT), 'utf8')).toMatch(/^fake thumbnail 1080x1920 /);
    expect(fs.existsSync(project.at(WORK_DIR))).toBe(false);
  });

  it('no part of the title is on a command line', async () => {
    const project = folder();
    const { fake } = await traced(project, project.plan);
    const all = fake.calls.flatMap(({ args }) => args).join('\n');
    for (const line of project.plan.title?.lines ?? []) expect(all).not.toContain(line);
  });

  it('without a title the graph draws no text', async () => {
    const project = folder();
    const { texts } = await traced(project, { ...project.plan, title: null });
    expect([...texts]).toEqual([['graph.txt', `${GRAPH_START}${GRAPH_END}`]]);
    expect(fs.existsSync(project.at(OUTPUT))).toBe(true);
  });

  it('the thumbnail appears only after the checks', async () => {
    const project = folder();
    const seen: boolean[] = [];
    const look = (): undefined => {
      seen.push(fs.existsSync(project.at(OUTPUT)));
      return undefined;
    };
    await render(project, fakeFfmpeg({ on: { thumbnail: look, 'thumbnail probe': look, 'thumbnail decode': look } }));
    expect(seen).toEqual([false, false, false]);
    expect(fs.existsSync(project.at(OUTPUT))).toBe(true);
  });

  const probed = (change: (streams: Record<string, unknown>[]) => void): FakeFfmpegOptions => ({
    editProbe: ({ streams }) => {
      change(streams);
    },
  });
  it.each<readonly [string, AssemblyErrorCode, string, FakeFfmpegOptions]>([
    ['a wrong width', 'check_failed', 'the width is 1078, expected 1080', probed((streams) => {
      Object.assign(streams[0] ?? {}, { width: 1078 });
    })],
    ['a wrong height', 'check_failed', 'the height is 1918, expected 1920', probed((streams) => {
      Object.assign(streams[0] ?? {}, { height: 1918 });
    })],
    ['another codec', 'check_failed', 'the codec is png, expected mjpeg', probed((streams) => {
      Object.assign(streams[0] ?? {}, { codec_name: 'png' });
    })],
    ['two streams', 'check_failed', 'the number of streams is 2, expected 1', probed((streams) => {
      streams.push({ ...streams[0] });
    })],
    ['a decode with an exit status', 'check_failed', 'the exit status of the decode is 69, expected 0',
      { on: { 'thumbnail decode': () => ({ exitCode: 69 }) } }],
    ['a decode with an error text', 'check_failed', 'overread 8',
      { on: { 'thumbnail decode': () => ({ stderrTail: '[mjpeg] overread 8\r\n' }) } }],
    ['ffprobe gives no JSON', 'tool_failed', 'ffprobe', { on: { 'thumbnail probe': () => ({ stdout: 'no JSON' }) } }],
    ['ffprobe fails', 'tool_failed', 'ffprobe', { on: { 'thumbnail probe': () => ({ exitCode: 1 }) } }],
    ['FFmpeg fails', 'tool_failed', 'the thumbnail', { on: { thumbnail: () => ({ exitCode: 1 }) } }],
    ['FFmpeg stalls', 'stalled', 'the thumbnail', { on: { thumbnail: () => ({ ended: 'stalled' }) } }],
  ])('%s', async (_name, code, text, options) => {
    const project = folder();
    expect(await failure(project, code, render(project, fakeFfmpeg(options)))).toContain(text);
  });

  it.each(['before the start', 'thumbnail', 'thumbnail decode', 'after the last tool'] as const)('a stop: %s', async (when) => {
    const project = folder();
    const stop = new AbortController();
    if (when === 'before the start') stop.abort();
    const abort = (): undefined => {
      stop.abort();
      return undefined;
    };
    const fake = fakeFfmpeg({ on: when === 'thumbnail' || when === 'thumbnail decode' ? { [when]: abort } : {} });
    await failure(project, 'stopped', render(project, fake, { signal: stop.signal, run: async (job, clock) => {
      const end = await fake.run(job, clock);
      if (when === 'after the last tool' && fake.callsOf('thumbnail decode').length > 0) stop.abort();
      return end;
    } }));
  });

  it('a recording that was changed before the call starts no tool', async () => {
    const project = folder();
    fs.appendFileSync(project.at(PICTURE), 'x');
    const fake = fakeFfmpeg();
    expect(await failure(project, 'input_changed', render(project, fake))).toContain(PICTURE);
    expect(fake.calls).toEqual([]);
  });

  it.each(['thumbnail', 'thumbnail decode'] as const)('a recording that is changed during the %s', async (kind) => {
    const project = folder();
    const fake = fakeFfmpeg({ on: { [kind]: () => {
      fs.appendFileSync(project.at(PICTURE), 'x');
      return undefined;
    } } });
    expect(await failure(project, 'input_changed', render(project, fake))).toContain(PICTURE);
  });

  it('a file that cannot be put in place: the message names it', async () => {
    const project = folder();
    const files = { ...nodeRenderFs, rename: () => Promise.reject(Object.assign(new Error('EPERM: scripted'), { code: 'EPERM' })) };
    expect(await failure(project, 'write_failed', render(project, fakeFfmpeg(), { fs: files }))).toContain(OUTPUT);
  });
});
