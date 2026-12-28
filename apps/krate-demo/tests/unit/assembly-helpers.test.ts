// The stand-ins of the assembly cases (specs/krate-demo-phase15/tasks.md T016; plan section 7.1): the fake FFmpeg and
// the hand-made assembly folder. The calls below are those of plan sections 3.7 and 3.8.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { PUBLISH_WORK_DIR, WORK_DIR } from '../../src/assembly/constants.ts';
import type { ToolEnd, ToolJob } from '../../src/assembly/ffmpeg.ts';
import { readWav } from '../../src/capture/wav.ts';
import { systemClock } from '../../src/host/clock.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { DEMO_TYPES } from '../../src/validator/demo-types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { DemoFileAction } from '../../src/validator/types.ts';
import { ASSEMBLY_PATH, writeAssemblyFolder } from '../helpers/assembly-files.ts';
import type { AssemblyFolder } from '../helpers/assembly-files.ts';
import { demoBytes, exampleContext } from '../helpers/demo-files.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg, FfmpegCallKind, ProbeAnswer } from '../helpers/fake-ffmpeg.ts';
import { runtimeImportGraph, runtimeSpecifiers } from '../helpers/import-graph.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { typeDemo } from '../helpers/type-demos.ts';
import type { NarrationWaits } from '../helpers/type-demos.ts';

const START = ['-hide_banner', '-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1'];
const RAW = ['-f', 'f32le', '-ar', '48000', '-ac', '2'];
const ONLY_FILES = ['-protocol_whitelist', 'file'];
const NO_OUTPUT = ['-f', 'null', '-'];
const LOUDNORM = 'loudnorm=I=-24:TP=-2:LRA=7:linear=true:measured_I=-24:measured_TP=-20:measured_LRA=1'
  + ':measured_thresh=-34:offset=0';
const VOICE = '../../media/narration.wav';
const ENVELOPE_AUDIO = '../../media/segments/envelope/plugin-audio.wav';

const measure = (input: readonly string[], stats: string, before = ''): readonly string[] =>
  [...START, ...ONLY_FILES, ...input, '-af', `${before}${LOUDNORM}:print_format=json:stats_file=${stats}`, ...NO_OUTPUT];
const limit = (input: string, output: string): readonly string[] => [...START, ...ONLY_FILES, ...RAW, '-i', input, '-af',
  'volume=0dB,aresample=192000,alimiter=limit=0.841:level=0:latency=1,aresample=48000', ...RAW, output];

/** One call of each kind, in an order in which every input exists. */
const CALLS: readonly { readonly kind: FfmpegCallKind; readonly args: readonly string[]; readonly writes: readonly string[] }[] = [
  { kind: 'version', args: ['-version'], writes: [] },
  { kind: 'resample', writes: ['envelope.f32'],
    args: [...START, ...ONLY_FILES, '-f', 'wav', '-i', ENVELOPE_AUDIO, '-af', 'aresample=48000', '-f', 'f32le', 'envelope.f32'] },
  { kind: 'plugin measurement', args: measure([...RAW, '-i', 'plugin.f32'], 'plugin.json'), writes: ['plugin.json'] },
  { kind: 'voice measurement', args: measure(['-f', 'wav', '-i', VOICE], 'voice.json'), writes: ['voice.json'] },
  { kind: 'mix measurement', args: measure([...RAW, '-i', 'mix.f32'], 'mix.json'), writes: ['mix.json'] },
  { kind: 'limit', args: limit('mix.f32', 'limited.f32'), writes: ['limited.f32'] },
  { kind: 'mix measurement', args: measure([...RAW, '-i', 'limited.f32'], 'limited.json'), writes: ['limited.json'] },
  { kind: 'encode', writes: ['audio.m4a'],
    args: [...START, ...ONLY_FILES, ...RAW, '-i', 'limited.f32', '-c:a', 'aac', '-b:a', '256000', 'audio.m4a'] },
  { kind: 'verify', writes: ['verify.json'],
    args: measure(['-f', 'mov', '-i', 'audio.m4a'], 'verify.json', 'aresample=192000,') },
  { kind: 'render', writes: ['video.mp4'],
    args: [...START, ...ONLY_FILES, '-f', 'matroska', '-threads', '4', '-i', '../../media/segments/cutoff/screen-recording.mkv',
      ...ONLY_FILES, '-f', 'mov', '-i', 'audio.m4a', ...ONLY_FILES, '-f', 'ffmetadata', '-i', 'chapters.txt',
      '-/filter_complex', 'graph.txt', '-map', '[v]', '-c:v', 'libx264', '-c:a', 'copy', 'video.mp4'] },
  { kind: 'probe', args: ['-v', 'error', '-show_streams', '-show_format', '-show_chapters', '-of', 'json', 'video.mp4'], writes: [] },
  { kind: 'full decode', args: [...START, '-xerror', ...ONLY_FILES, '-f', 'mov', '-i', 'video.mp4', ...NO_OUTPUT], writes: [] },
];

function argsOf(kind: FfmpegCallKind): readonly string[] {
  const call = CALLS.find((c) => c.kind === kind);
  if (call === undefined) throw new Error(`no call of kind ${kind}`);
  return call.args;
}

/** The calls of specs/krate-demo-phase22/plan.md section 3.8, "Thumbnail". */
const THUMBNAIL = [...START, ...ONLY_FILES, '-f', 'matroska', '-i', '../../media/segments/cutoff/screen-recording.mkv',
  '-/filter_complex', 'graph.txt', '-map', '[v]', '-frames:v', '1', '-c:v', 'mjpeg', '-q:v', '2', '-f', 'image2', '-update', '1',
  'thumbnail.jpg'];
const THUMBNAIL_PROBE = ['-v', 'error', ...ONLY_FILES, '-f', 'image2', '-show_streams', '-of', 'json', 'thumbnail.jpg'];
const THUMBNAIL_DECODE = [...START, '-xerror', ...ONLY_FILES, '-f', 'image2', '-i', 'thumbnail.jpg', ...NO_OUTPUT];
const THUMBNAIL_GRAPH = '[0:v]trim=start_frame=3:end_frame=4,pad=1080:1920:0:480:color=0x141414,ass=filename=text.ass[v]';

/** What a render without an edit list has beside the arguments of today (plan section 3.8, "No edit list"). */
const SETTS = ['-bsf:a', 'setts=duration=min(DURATION\\,215744-PTS)'];
const NO_EDIT_LIST = ['-use_editlist', '0'];
const OFFSETS = ['-movflags', '+faststart+negative_cts_offsets'];
const renderWith = (...more: readonly (readonly string[])[]): readonly string[] =>
  [...argsOf('render').slice(0, -1), ...more.flat(), 'video.mp4'];

/** The path of every box in the file, a child after its parent. */
function boxesIn(data: Buffer, parent = ''): readonly string[] {
  const boxes: string[] = [];
  for (let at = 0; at < data.length;) {
    const size = data.readUInt32BE(at);
    if (size < 8 || at + size > data.length) throw new Error(`a box of ${String(size)} bytes at ${String(at)}`);
    const name = `${parent}${data.toString('latin1', at + 4, at + 8)}`;
    boxes.push(name);
    if (/(^|\/)(moov|trak|edts)$/.test(name)) boxes.push(...boxesIn(data.subarray(at + 8, at + size), `${name}/`));
    at += size;
  }
  return boxes;
}

describe('the assembly helpers', () => {
  const temp = useTempDir('krate-demo-p15-helpers-');

  /** The folder, with a work folder that holds what the application itself writes there. */
  function folderWithWork(name = 'project'): AssemblyFolder & { readonly work: string } {
    const folder = writeAssemblyFolder(path.join(temp.path, name));
    const work = path.join(folder.projectDir, ...WORK_DIR.split('/'));
    fs.mkdirSync(work);
    const samples = new Uint8Array(Float32Array.from({ length: 200 }, (_, n) => n / 400).buffer);
    fs.writeFileSync(path.join(work, 'plugin.f32'), samples);
    fs.writeFileSync(path.join(work, 'mix.f32'), samples);
    fs.writeFileSync(path.join(work, 'graph.txt'), '[0:v]null,ass=filename=text.ass,setparams=range=tv[v]');
    fs.writeFileSync(path.join(work, 'text.ass'), 'text');
    fs.writeFileSync(path.join(work, 'chapters.txt'), ';FFMETADATA1\n');
    return { ...folder, work };
  }

  function start(fake: FakeFfmpeg, work: string, args: readonly string[], more: Partial<ToolJob> = {}): Promise<ToolEnd> {
    const exe = args.includes('-show_streams') ? 'C:/tools/ffprobe.exe' : 'C:/tools/ffmpeg.exe';
    return fake.run({ exe, args, cwd: work, env: {}, signal: new AbortController().signal, ...more }, systemClock);
  }

  const readText = (work: string, file: string): string => fs.readFileSync(path.join(work, file), 'utf8');
  const levelIn = (work: string, file: string): unknown => {
    const stats = JSON.parse(readText(work, file)) as Readonly<Record<string, unknown>>;
    return [stats['input_i'], stats['input_tp']];
  };

  it('it refuses stats_file without print_format=json, as FFmpeg does', async () => {
    const { work } = folderWithWork();
    const fake = fakeFfmpeg();
    const args = argsOf('mix measurement');
    const without = args.map((a) => a.replace(':print_format=json', ''));

    const end = await start(fake, work, without);
    expect(end).toMatchObject({ ended: 'exit', exitCode: 4294967274 });
    expect(end.stderrTail).toContain('stats_file requested but print_format not specified');
    expect(fs.existsSync(path.join(work, 'mix.json'))).toBe(false);
    // In another filter of the chain it does not count.
    expect((await start(fake, work, without.map((a) => a.replace('loudnorm=', 'other=print_format=json,loudnorm=')))).exitCode)
      .not.toBe(0);

    expect((await start(fake, work, args)).exitCode).toBe(0);
    expect(fs.existsSync(path.join(work, 'mix.json'))).toBe(true);
  });

  it('it records every call', async () => {
    const { work } = folderWithWork();
    const fake = fakeFfmpeg();
    for (const { args } of CALLS) expect(await start(fake, work, args)).toMatchObject({ ended: 'exit', exitCode: 0 });

    expect(fake.calls.map((call) => call.kind)).toEqual(CALLS.map((call) => call.kind));
    expect(fake.calls.map((call) => call.args)).toEqual(CALLS.map((call) => call.args));
    expect(fake.calls.every((call) => call.cwd === work)).toBe(true);
    expect(fake.callsOf('mix measurement').map((call) => call.args)).toEqual(
      CALLS.filter((call) => call.kind === 'mix measurement').map((call) => call.args));
    await expect(start(fake, work, ['-i', 'mix.f32', 'mix.flac'])).rejects.toThrow('mix.flac');
  });

  it('it writes the file each kind of call names', async () => {
    const { work } = folderWithWork();
    const fake = fakeFfmpeg();
    for (const { kind, args, writes } of CALLS) {
      const before = fs.readdirSync(work);
      await start(fake, work, args);
      expect(fs.readdirSync(work).filter((name) => !before.includes(name)), kind).toEqual(writes);
    }
    expect(readText(work, 'limited.f32')).toBe(readText(work, 'mix.f32'));
  });

  it('a resampled recording has its own channels and its length at 48 kHz', async () => {
    const { work } = folderWithWork();
    const source = await readWav(path.resolve(work, ENVELOPE_AUDIO));
    if (!source.ok) throw new Error(source.reason);
    expect(source.wav).toMatchObject({ sampleRate: 44_100, channels: 1 });

    await start(fakeFfmpeg(), work, argsOf('resample'));
    expect(fs.statSync(path.join(work, 'envelope.f32')).size).toBe(Math.round(source.wav.frames * 48_000 / 44_100) * 4);
    await start(fakeFfmpeg(), work, argsOf('resample').flatMap((a) => (a === 'envelope.f32' ? ['-ac', '2', a] : [a])));
    expect(fs.statSync(path.join(work, 'envelope.f32')).size).toBe(Math.round(source.wav.frames * 48_000 / 44_100) * 8);
  });

  it('a missing input ends the call as FFmpeg ends it', async () => {
    const { work } = folderWithWork();
    const fake = fakeFfmpeg();
    const end = await start(fake, work, argsOf('render')); // no audio.m4a yet
    expect(end).toMatchObject({ ended: 'exit', exitCode: 4294967294, lastFrame: null });
    expect(end.stderrTail).toContain('audio.m4a');
    expect(fs.existsSync(path.join(work, 'video.mp4'))).toBe(false);
    expect(await start(fake, work, argsOf('probe'))).toMatchObject({ exitCode: 1 });

    fs.writeFileSync(path.join(work, 'audio.m4a'), 'a');
    fs.rmSync(path.join(work, 'text.ass'));
    expect((await start(fake, work, argsOf('render'))).stderrTail).toContain('text.ass');
  });

  it('the video stands for its arguments, texts and inputs, not for its folder', async () => {
    const render = async (name: string, change?: (work: string) => void): Promise<string> => {
      const { work } = folderWithWork(name);
      fs.writeFileSync(path.join(work, 'audio.m4a'), 'a');
      change?.(work);
      expect((await start(fakeFfmpeg(), work, argsOf('render'))).exitCode).toBe(0);
      return readText(work, 'video.mp4');
    };
    const first = await render('one');
    expect(await render('two')).toBe(first);
    expect(await render('three', (work) => {
      fs.writeFileSync(path.join(work, 'text.ass'), 'other text');
    })).not.toBe(first);
  });

  it('it names the calls of a thumbnail, writes its file and answers ffprobe with the canvas size', async () => {
    const { work, projectDir } = folderWithWork();
    fs.rmSync(path.join(projectDir, ASSEMBLY_PATH)); // a thumbnail is made without one
    fs.writeFileSync(path.join(work, 'graph.txt'), THUMBNAIL_GRAPH);
    const edited: string[] = [];
    const fake = fakeFfmpeg({ editProbe: (_answer, kind) => {
      edited.push(kind);
    } });
    expect(await start(fake, work, THUMBNAIL_PROBE)).toMatchObject({ exitCode: 1 }); // no file yet

    const before = fs.readdirSync(work);
    expect(await start(fake, work, THUMBNAIL)).toMatchObject({ ended: 'exit', exitCode: 0, stderrTail: '' });
    expect(fs.readdirSync(work).filter((name) => !before.includes(name))).toEqual(['thumbnail.jpg']);
    const end = await start(fake, work, THUMBNAIL_PROBE);
    expect((JSON.parse(end.stdout) as ProbeAnswer).streams).toMatchObject([
      { codec_type: 'video', codec_name: 'mjpeg', width: 1080, height: 1920, pix_fmt: 'yuvj420p' }]);
    expect(await start(fake, work, THUMBNAIL_DECODE)).toMatchObject({ ended: 'exit', exitCode: 0, stderrTail: '' });
    expect(fake.calls.map((call) => call.kind))
      .toEqual(['thumbnail probe', 'thumbnail', 'thumbnail probe', 'thumbnail decode']);
    expect(edited).toEqual(['thumbnail probe']);

    fs.rmSync(path.join(work, 'text.ass'));
    expect((await start(fake, work, THUMBNAIL)).stderrTail).toContain('text.ass');
  });

  it('a render for `editList: false` is an MP4 without an edit list, refused without one of its three arguments', async () => {
    const { work, projectDir, assembly } = folderWithWork();
    fs.writeFileSync(path.join(work, 'audio.m4a'), 'a');
    fs.writeFileSync(path.join(projectDir, ASSEMBLY_PATH),
      JSON.stringify({ ...assembly, format: { ...assembly.format, editList: false } }));
    const video = path.join(work, 'video.mp4');
    const fake = fakeFfmpeg();
    for (const [missing, args] of [
      ['setts', renderWith(NO_EDIT_LIST, OFFSETS)],
      ['-use_editlist 0', renderWith(SETTS, OFFSETS)],
      ['-use_editlist 0', renderWith(SETTS, ['-use_editlist', '1'], OFFSETS)],
      ['negative_cts_offsets', renderWith(SETTS, NO_EDIT_LIST, ['-movflags', '+faststart'])],
    ] as const) {
      await expect(start(fake, work, args)).rejects.toThrow(missing);
      expect(fs.existsSync(video)).toBe(false);
    }

    expect(await start(fake, work, renderWith(SETTS, NO_EDIT_LIST, OFFSETS))).toMatchObject({ exitCode: 0, lastFrame: 271 });
    const first = fs.readFileSync(video);
    const boxes = boxesIn(first);
    expect(boxes.filter((name) => !name.includes('/'))).toEqual(['ftyp', 'moov', 'mdat']);
    expect(boxes.filter((name) => name === 'moov/trak')).toHaveLength(2);
    expect(boxes.filter((name) => name.includes('elst'))).toEqual([]);
    // This one stands for its inputs too.
    fs.writeFileSync(path.join(work, 'text.ass'), 'other text');
    await start(fake, work, renderWith(SETTS, NO_EDIT_LIST, OFFSETS));
    expect(fs.readFileSync(video).equals(first)).toBe(false);
  });

  it('the default render\'s file is as before: one text with the hash of its arguments and inputs', async () => {
    const { work } = folderWithWork();
    fs.writeFileSync(path.join(work, 'audio.m4a'), 'a');
    const args = argsOf('render');
    await start(fakeFfmpeg(), work, args);
    const hashes = ['../../media/segments/cutoff/screen-recording.mkv', 'audio.m4a', 'chapters.txt', 'graph.txt', 'text.ass']
      .map((file) => sha256Hex(fs.readFileSync(path.resolve(work, file))));
    expect(readText(work, 'video.mp4')).toBe(`fake video ${sha256Hex(JSON.stringify([args, hashes]))}`);
  });

  it('it finds the assembly of an export with a preset, also beside that of the default export', async () => {
    const { work, projectDir, assembly } = folderWithWork();
    const publish = path.join(projectDir, PUBLISH_WORK_DIR);
    fs.mkdirSync(publish, { recursive: true });
    fs.writeFileSync(path.join(publish, 'assembly.json'),
      JSON.stringify({ ...assembly, format: { ...assembly.format, width: 1080, height: 1920 } }));
    fs.writeFileSync(path.join(work, 'video.mp4'), 'v');
    const fake = fakeFfmpeg();
    const width = async (): Promise<unknown> =>
      (JSON.parse((await start(fake, work, argsOf('probe'))).stdout) as ProbeAnswer).streams[0]?.['width'];

    await start(fake, work, argsOf('voice measurement')); // both assemblies have this voice
    expect(await width()).toBe(1080);
    fs.rmSync(path.join(projectDir, ASSEMBLY_PATH));
    expect(await width()).toBe(1080);
    fs.writeFileSync(path.join(projectDir, ASSEMBLY_PATH), JSON.stringify(assembly));
    fs.rmSync(publish, { recursive: true });
    expect(await width()).toBe(1920);
  });

  it('it answers ffprobe from the assembly', async () => {
    const { work } = folderWithWork();
    fs.writeFileSync(path.join(work, 'video.mp4'), 'v');
    const end = await start(fakeFfmpeg(), work, argsOf('probe'));
    expect(end).toMatchObject({ ended: 'exit', exitCode: 0, lastFrame: null, stderrTail: '' });
    const answer = JSON.parse(end.stdout) as ProbeAnswer;
    expect(answer.streams.map((stream) => stream['codec_type'])).toEqual(['video', 'audio', 'data']);
    expect(answer.streams[0]).toMatchObject({
      codec_name: 'h264', codec_tag_string: 'avc1', width: 1920, height: 1080, pix_fmt: 'yuv420p', color_range: 'tv',
      color_space: 'bt709', r_frame_rate: '60/1', avg_frame_rate: '60/1', duration: '4.516667', nb_frames: '271',
    });
    expect(answer.streams[1]).toMatchObject({ codec_name: 'aac', sample_rate: '48000', channels: 2, duration: '4.516000' });
    expect(answer.chapters).toMatchObject([
      { start_time: '0.000000', end_time: '2.716000', tags: { title: 'Filter = cutoff; #1' } },
      { start_time: '2.716000', end_time: '4.516000', tags: { title: 'The envelope' } },
    ]);

    const wrong = fakeFfmpeg({ editProbe: (a) => { a.streams.splice(1, 1); } });
    expect((JSON.parse((await start(wrong, work, argsOf('probe'))).stdout) as ProbeAnswer).streams).toHaveLength(2);
  });

  it('it takes the preview assembly for a render whose voice is the preview\'s', async () => {
    const { work, projectDir, assembly } = folderWithWork();
    const voice = 'render/preview-narration.wav';
    fs.copyFileSync(path.join(projectDir, 'media/narration.wav'), path.join(projectDir, voice));
    fs.writeFileSync(path.join(projectDir, 'render/preview-assembly.json'), JSON.stringify({
      ...assembly, totalFrames: 135, format: { ...assembly.format, frameRate: 30 },
      audio: { ...assembly.audio, voice: { ...assembly.audio.voice, file: voice } },
    }));
    fs.writeFileSync(path.join(work, 'video.mp4'), 'v');
    const fake = fakeFfmpeg();

    await start(fake, work, argsOf('voice measurement').map((a) => (a === VOICE ? `../../${voice}` : a)));
    expect((await start(fake, work, argsOf('full decode'))).lastFrame).toBe(135);
    await start(fake, work, argsOf('voice measurement'));
    expect((await start(fake, work, argsOf('full decode'))).lastFrame).toBe(271);
  });

  it('a render and a full decode report their frames up to the last one', async () => {
    const { work } = folderWithWork();
    fs.writeFileSync(path.join(work, 'audio.m4a'), 'a');
    for (const kind of ['render', 'full decode'] as const) {
      const frames: number[] = [];
      const end = await start(fakeFfmpeg(), work, argsOf(kind), { onFrame: (frame) => frames.push(frame) });
      expect(end.lastFrame).toBe(271);
      expect(frames.length).toBeGreaterThan(1);
      expect(frames).toEqual([...frames].sort((a, b) => a - b));
      expect(frames.at(-1)).toBe(271);
    }
  });

  it('the measured levels are the script\'s, in order, and by default need no second limiter pass', async () => {
    const { work } = folderWithWork();
    const byDefault = fakeFfmpeg();
    await start(byDefault, work, argsOf('mix measurement'));
    expect(levelIn(work, 'mix.json')).toEqual(['-14.00', '-1.50']); // the target, and under the limit of -1 dBTP

    const fake = fakeFfmpeg({ levels: {
      'plugin measurement': [{ lufs: null }],
      verify: [{ peakDb: -0.25 }, { lufs: -15.5, peakDb: -1.2 }],
    } });
    await start(fake, work, argsOf('plugin measurement'));
    expect(levelIn(work, 'plugin.json')).toEqual(['-inf', '-inf']);
    fs.writeFileSync(path.join(work, 'audio.m4a'), 'a');
    const verified: unknown[] = [];
    for (let i = 0; i < 3; i += 1) {
      await start(fake, work, argsOf('verify'));
      verified.push(levelIn(work, 'verify.json'));
    }
    expect(verified).toEqual([['-14.00', '-0.25'], ['-15.50', '-1.20'], ['-15.50', '-1.20']]); // the last one stays
  });

  it.each<[string, Partial<ToolEnd>, ToolEnd]>([
    ['a failed exit', { exitCode: 1, stderrTail: 'Conversion failed!' },
      { ended: 'exit', exitCode: 1, stdout: '', stderrTail: 'Conversion failed!', lastFrame: null }],
    ['stalled', { ended: 'stalled', lastFrame: 40 },
      { ended: 'stalled', exitCode: null, stdout: '', stderrTail: '', lastFrame: 40 }],
    ['stopped', { ended: 'stopped' }, { ended: 'stopped', exitCode: null, stdout: '', stderrTail: '', lastFrame: null }],
    ['not_started', { ended: 'not_started', stderrTail: 'spawn ENOENT' },
      { ended: 'not_started', exitCode: null, stdout: '', stderrTail: 'spawn ENOENT', lastFrame: null }],
  ])('a scripted end is returned for the call the test names: %s', async (_name, scripted, expected) => {
    const { work } = folderWithWork();
    fs.writeFileSync(path.join(work, 'audio.m4a'), 'a');
    const fake = fakeFfmpeg({ on: { render: () => scripted } });
    expect(await start(fake, work, argsOf('render'))).toEqual(expected);
    expect(fs.existsSync(path.join(work, 'video.mp4'))).toBe(false);
    expect((await start(fake, work, argsOf('limit'))).exitCode).toBe(0);
    expect(fake.calls.map((call) => call.kind)).toEqual(['render', 'limit']);
  });

  it('a scripted end that is no failure changes the members it names', async () => {
    const { work } = folderWithWork();
    fs.writeFileSync(path.join(work, 'video.mp4'), 'v');
    const fake = fakeFfmpeg({ on: { 'full decode': () => ({ stderrTail: 'one line' }), probe: () => ({ stdout: 'no JSON' }) } });
    expect(await start(fake, work, argsOf('full decode')))
      .toEqual({ ended: 'exit', exitCode: 0, stdout: '', stderrTail: 'one line', lastFrame: 271 });
    expect(await start(fake, work, argsOf('probe'))).toMatchObject({ exitCode: 0, stdout: 'no JSON' });
  });

  it('a hook can change an input during a call', async () => {
    const { work, projectDir, assembly } = folderWithWork();
    fs.writeFileSync(path.join(work, 'audio.m4a'), 'a');
    const recording = 'media/segments/cutoff/screen-recording.mkv';
    const fake = fakeFfmpeg({ on: { render: () => {
      fs.appendFileSync(path.join(projectDir, recording), 'x');
    } } });
    expect((await start(fake, work, argsOf('render'))).exitCode).toBe(0);
    expect(fs.existsSync(path.join(work, 'video.mp4'))).toBe(true);
    expect(sha256Hex(fs.readFileSync(path.join(projectDir, recording))))
      .not.toBe(assembly.files.find((file) => file.path === recording)?.sha256);
  });

  it('a call whose signal is aborted, before or during it, is stopped and writes nothing', async () => {
    const { work } = folderWithWork();
    const stop = new AbortController();
    const fake = fakeFfmpeg({ on: { limit: async () => {
      await Promise.resolve();
      stop.abort();
    } } });
    for (let i = 0; i < 2; i += 1) {
      expect(await start(fake, work, argsOf('limit'), { signal: stop.signal })).toMatchObject({ ended: 'stopped', exitCode: null });
    }
    expect(fs.existsSync(path.join(work, 'limited.f32'))).toBe(false);
  });

  it('the hand-made folder\'s files have the hashes its assembly states', () => {
    const { projectDir, assembly } = writeAssemblyFolder(path.join(temp.path, 'project'));
    const onDisk = listTree(projectDir).filter((entry) => entry.kind === 'file').map((entry) => entry.path);
    expect(onDisk.sort()).toEqual([...assembly.files.map((file) => file.path), ASSEMBLY_PATH].sort());
    expect(assembly.files.map((file) => file.path)).toEqual([
      'media/narration.wav',
      'media/segments/cutoff/plugin-audio.wav', 'media/segments/cutoff/screen-recording.mkv',
      'media/segments/envelope/plugin-audio.wav', 'media/segments/envelope/screen-recording.mkv',
    ]);
    for (const file of assembly.files) {
      expect(sha256Hex(fs.readFileSync(path.join(projectDir, file.path))), file.path).toBe(file.sha256);
    }
    expect(JSON.parse(fs.readFileSync(path.join(projectDir, ASSEMBLY_PATH), 'utf8'))).toEqual(assembly);
  });

  it('the hand-made assembly has consistent numbers and every kind of member', async () => {
    const { projectDir, assembly } = writeAssemblyFolder(path.join(temp.path, 'project'));
    expect(new Set(assembly.pieces.map((piece) => piece.kind))).toEqual(new Set(['card', 'run', 'held']));
    expect(new Set(assembly.texts.map((text) => text.role)))
      .toEqual(new Set(['opening_title', 'section_title', 'closing_line', 'subtitle']));
    expect([assembly.cues.length, assembly.chapters.length, assembly.audio.plugin.length]).toEqual([2, 2, 2]);

    let frame = 0;
    for (const piece of assembly.pieces) {
      expect(piece.fromFrame).toBe(frame);
      frame += piece.frames;
    }
    expect(frame).toBe(assembly.totalFrames);
    expect(assembly.texts.every((text) => text.fromFrame < text.toFrame && text.toFrame <= frame)).toBe(true);
    const totalMs = assembly.chapters.at(-1)?.endMs ?? 0;
    expect(assembly.audio.totalSamples).toBe(totalMs * 48);
    expect(assembly.totalFrames).toBe(Math.round(totalMs * assembly.format.frameRate / 1000));
    for (const part of assembly.audio.plugin) {
      expect(part.samples).toBe(Math.round((part.toSample - part.fromSample) * 48_000 / part.sourceRate));
      expect(part.atSample + part.samples).toBeLessThanOrEqual(assembly.audio.totalSamples);
      const read = await readWav(path.join(projectDir, part.file));
      if (!read.ok) throw new Error(read.reason);
      expect(read.wav).toMatchObject({ sampleRate: part.sourceRate, channels: part.channels });
      expect(read.wav.frames).toBeGreaterThan(part.toSample);
    }
    const track = await readWav(path.join(projectDir, assembly.audio.voice.file));
    if (!track.ok) throw new Error(track.reason);
    expect(track.wav).toMatchObject({ sampleRate: 48_000, channels: 2 });
    expect(assembly.audio.voice.atSample + track.wav.frames).toBeLessThanOrEqual(assembly.audio.totalSamples);
    expect(track.wav.samples.some((sample) => sample !== 0)).toBe(true);
  });

  it('a change is made before the files are written, and the hashes follow', async () => {
    const plain = writeAssemblyFolder(path.join(temp.path, 'plain'));
    const { projectDir, assembly } = writeAssemblyFolder(path.join(temp.path, 'changed'), (a) => {
      for (const part of a.audio.plugin) {
        part.file = 'media/other.wav';
        part.sourceRate = 96_000;
        part.channels = 2;
      }
      a.settings.targetLufs = -20;
    });
    expect(plain.assembly.settings.targetLufs).toBe(-14);
    expect(JSON.parse(fs.readFileSync(path.join(projectDir, ASSEMBLY_PATH), 'utf8'))).toEqual(assembly);
    expect(assembly.files.map((file) => file.path)).toEqual(['media/narration.wav', 'media/other.wav',
      'media/segments/cutoff/screen-recording.mkv', 'media/segments/envelope/screen-recording.mkv']);
    const other = fs.readFileSync(path.join(projectDir, 'media/other.wav'));
    expect(assembly.files[1]?.sha256).toBe(sha256Hex(other));
    expect(await readWav(path.join(projectDir, 'media/other.wav'))).toMatchObject({ ok: true, wav: { sampleRate: 96_000, channels: 2 } });
  });

  it.each(['fake-ffmpeg', 'assembly-files'])('%s.ts runs in plain Node: nothing it imports needs vitest', (name) => {
    const packageDir = path.join(import.meta.dirname, '../..');
    const reached = [...runtimeImportGraph(`tests/helpers/${name}.ts`)];
    expect(reached).toContain(`tests/helpers/${name}.ts`);
    expect(reached.filter((file) =>
      runtimeSpecifiers(fs.readFileSync(path.join(packageDir, file), 'utf8')).includes('vitest'))).toEqual([]);
  });
});

describe('typeDemo', () => {
  const flagged = (a: DemoFileAction): boolean => a.type === 'wait' && a.untilNarrationEnds === true;
  const isNote = (a: DemoFileAction): boolean => a.type === 'midi';
  const lengthOf = (actions: readonly DemoFileAction[]): number =>
    actions.reduce((ms, a) => (a.type === 'wait' ? ms + a.durationMs : ms), 0);

  it.each<NarrationWaits>(['used', 'unused', 'none'])('a file with the narration waits "%s" has 0 errors', (waits) => {
    const { report } = validateDemo(demoBytes(typeDemo('short_feature_walkthrough', 121_000, waits)), exampleContext());
    expect(report.findings.filter((f) => f.severity === 'error')).toEqual([]);
    expect(report.valid).toBe(true);
  });

  it('every type, and no type', () => {
    expect(DEMO_TYPES.map((type) => typeDemo(type, 5000, 'none').demoType)).toEqual(DEMO_TYPES);
    expect(typeDemo(undefined, 5000, 'none')).not.toHaveProperty('demoType');
  });

  it.each([[1000, 1], [120_000, 1], [120_001, 2], [601_000, 6], [7_680_000, 64], [7_680_001, 64]])(
    'a run of %i ms has %i segments of 1000 to 120 000 ms', (runMs, count) => {
      const { segments, targetDurationMs } = typeDemo(undefined, runMs, 'none');
      expect([segments.length, targetDurationMs]).toEqual([count, runMs]);
      let endMs = 0;
      for (const { startTimeMs, actions } of segments) {
        const length = lengthOf(actions);
        expect(length).toBeGreaterThanOrEqual(1000);
        expect(length).toBeLessThanOrEqual(120_000);
        expect(startTimeMs).toBeGreaterThanOrEqual(endMs);
        endMs = startTimeMs + length;
      }
      expect(endMs).toBe(runMs);
    });

  it('a used wait has a note after it, an unused one has nothing after it, and "none" has no such wait', () => {
    for (const { actions } of typeDemo('feature_deep_dive', 121_000, 'used').segments) {
      expect(actions.filter(flagged)).toHaveLength(1);
      expect(actions.slice(actions.findIndex(flagged)).some(isNote)).toBe(true);
    }
    for (const { actions } of typeDemo('feature_deep_dive', 121_000, 'unused').segments) {
      expect(actions.findIndex(flagged)).toBe(actions.length - 1);
      expect(actions.some(isNote)).toBe(true);
    }
    const none = typeDemo('feature_deep_dive', 121_000, 'none').segments.flatMap((s) => s.actions);
    expect(none.some(isNote)).toBe(true);
    expect(none.filter(flagged)).toEqual([]);
    expect(() => typeDemo('feature_deep_dive', 1000, 'used')).toThrow('too short');
  });
});
