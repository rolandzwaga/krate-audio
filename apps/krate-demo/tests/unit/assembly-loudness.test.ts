// The finished audio (specs/krate-demo-phase15/tasks.md T022; plan section 3.8; SC-027 but for the command, the last
// bullet of SC-013; FR-046, FR-048 to FR-050), on the fake FFmpeg and the hand-made assembly folder. The three files of
// tests/fixtures/assembly/ are what FFmpeg 9.1 wrote for the arguments of plan section 3.8: a 12 kHz tone whose peaks
// lie between the samples, its AAC measured at 192 kHz, and silence.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { prepareAudio, readLoudness } from '../../src/assembly/audio.ts';
import { WORK_DIR } from '../../src/assembly/constants.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { RenderContext } from '../../src/assembly/deps.ts';
import type { AssemblyErrorCode } from '../../src/assembly/errors.ts';
import type { ToolEnd } from '../../src/assembly/ffmpeg.ts';
import type { Assembly } from '../../src/assembly/index.ts';
import { mixBlock, pluginBlock } from '../../src/assembly/mix.ts';
import { readWav } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { systemClock } from '../../src/host/clock.ts';
import { floatWavHeader } from '../../src/narration/wav-writer.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { writeAssemblyFolder } from '../helpers/assembly-files.ts';
import type { AssemblyFolder, Draft } from '../helpers/assembly-files.ts';
import { writeFloatWav } from '../helpers/capture-wav.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg, FakeFfmpegOptions, FfmpegCall } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const FIXTURES = path.join(import.meta.dirname, '../fixtures/assembly');
const CUTOFF = 'media/segments/cutoff/plugin-audio.wav';
const ENVELOPE = 'media/segments/envelope/plugin-audio.wav';

const failure = (code: AssemblyErrorCode): unknown => expect.objectContaining({ name: 'AssemblyError', code });
const thrownBy = (run: () => unknown): unknown => {
  try {
    return run();
  } catch (error) {
    return error;
  }
};
const after = (call: FfmpegCall, option: string): string => call.args[call.args.indexOf(option) + 1] ?? '';
const filterOf = (call: FfmpegCall): string => after(call, '-af');
/** The limiter values of the calls, in dB. */
const limitsOf = (fake: FakeFfmpeg): readonly number[] => fake.callsOf('limit').map((call) =>
  20 * Math.log10(Number(/alimiter=limit=([\d.]+):/.exec(filterOf(call))?.[1])));
/** The gains in front of the limiter, in dB. */
const volumesOf = (fake: FakeFfmpeg): readonly number[] => fake.callsOf('limit').map((call) =>
  Number(/^volume=(-?[\d.]+)dB,/.exec(filterOf(call))?.[1]));

describe('readLoudness', () => {
  const read = (name: string): string => fs.readFileSync(path.join(FIXTURES, `loudnorm-${name}.json`), 'utf8');

  it('reads what FFmpeg writes', () => {
    expect(readLoudness(read('tone'))).toEqual({ lufs: 2.45, peakDb: -3.93 });
    // The same tone: only this form sees the peaks between the samples.
    expect(readLoudness(read('tone-192k'))).toEqual({ lufs: 2.45, peakDb: -0.33 });
    expect(readLoudness(read('silence'))).toEqual({ lufs: null, peakDb: null });
  });

  it.each([
    ['no text', ''], ['text that is not JSON', 'size=N/A time=00:00:03.00'], ['JSON that is no object', 'null'],
    ['a missing loudness', '{"input_tp": "-1.00"}'], ['a missing peak', '{"input_i": "-14.00"}'],
    ['a word', '{"input_i": "abc", "input_tp": "-1.00"}'], ['a word as the peak', '{"input_i": "-14.00", "input_tp": "abc"}'],
    ['an empty text', '{"input_i": "", "input_tp": "-1.00"}'], ['nan', '{"input_i": "nan", "input_tp": "-1.00"}'],
    ['inf', '{"input_i": "inf", "input_tp": "-1.00"}'], ['a number that is no text', '{"input_i": -14, "input_tp": "-1.00"}'],
  ])('%s is tool_failed', (_name, text) => {
    expect(thrownBy(() => readLoudness(text))).toEqual(failure('tool_failed'));
  });
});

describe('prepareAudio', () => {
  const temp = useTempDir('krate-demo-p15-loudness-');

  function project(name = 'project', change?: (assembly: Draft<Assembly>) => void): AssemblyFolder & { readonly work: string } {
    const folder = writeAssemblyFolder(path.join(temp.path, name), change);
    const work = path.join(folder.projectDir, ...WORK_DIR.split('/'));
    fs.mkdirSync(work);
    return { ...folder, work };
  }

  function contextOf(fake: FakeFfmpeg, { projectDir, work }: { readonly projectDir: string; readonly work: string },
    more: Partial<RenderContext> = {}): RenderContext {
    return {
      run: fake.run, clock: systemClock, fs: nodeRenderFs, projectDir, work,
      tools: { ffmpeg: 'C:/tools/ffmpeg.exe', ffprobe: 'C:/tools/ffprobe.exe' }, env: { MARK: 'env' },
      signal: new AbortController().signal, onProgress: () => undefined, ...more,
    };
  }

  const samplesOf = (work: string, file: string): Float32Array =>
    new Float32Array(new Uint8Array(fs.readFileSync(path.join(work, file))).buffer);
  const firstDifference = (a: Float32Array, b: Float32Array): number =>
    a.length === b.length ? a.findIndex((sample, n) => sample !== b[n]) : NaN;
  async function wavOf(projectDir: string, file: string): Promise<WavData> {
    const read = await readWav(path.join(projectDir, file));
    if (!read.ok) throw new Error(read.reason);
    return read.wav;
  }

  /** Prepares the hand-made project's audio with these answers. */
  async function prepare(options: FakeFfmpegOptions = {}, change?: (assembly: Draft<Assembly>) => void) {
    const folder = project('project', change);
    const fake = fakeFfmpeg(options);
    return { ...folder, fake, result: await prepareAudio(folder.assembly, contextOf(fake, folder)) };
  }

  it('one encode when nothing has to be corrected', async () => {
    const { fake, result, work } = await prepare({ levels: {
      'plugin measurement': [{ lufs: -26 }], 'voice measurement': [{ lufs: -20.5 }], 'mix measurement': [{ lufs: -15 }, {}],
      verify: [{ lufs: -14.25, peakDb: -1 }], // a peak on the limit is not over it
    } });
    expect(result).toEqual({
      file: 'audio.m4a', loudnessLufs: -14.25, truePeakDbtp: -1, gainsDb: { voice: 6.5, plugin: 12, mix: 1 },
      limiterDbtp: -1.5, encodes: 1, warnings: [],
    });
    expect(fs.existsSync(path.join(work, result.file))).toBe(true);
    expect(limitsOf(fake)).toEqual([expect.closeTo(-1.5, 4)]);
    expect(volumesOf(fake)).toEqual([1]);
    expect(fake.calls.map((call) => call.kind).filter((kind) => !/^(plugin|voice) /.test(kind)))
      .toEqual(['resample', 'mix measurement', 'limit', 'mix measurement', 'encode', 'verify']);
  });

  it('the configured levels, the target and the limit are the assembly\'s', async () => {
    const { fake, result } = await prepare({ levels: {
      'plugin measurement': [{ lufs: -26 }], 'voice measurement': [{ lufs: -20 }], 'mix measurement': [{ lufs: -15 }, {}],
    } }, ({ settings }) => {
      Object.assign(settings, { voiceLevelDb: 2, pluginLevelDb: -3, targetLufs: -16, truePeakDbtp: -2 });
    });
    expect(result).toMatchObject({ gainsDb: { voice: 6, plugin: 7, mix: -1 }, limiterDbtp: -2.5, warnings: [] });
    expect(limitsOf(fake)).toEqual([expect.closeTo(-2.5, 4)]);
    expect(volumesOf(fake)).toEqual([-1]);
  });

  it('over the limit once, then under it: exactly 2 encodes, the second limiter value lower by the excess', async () => {
    const { fake, result } = await prepare({ levels: { verify: [{ peakDb: -0.3 }, { peakDb: -1.1 }] } });
    expect(fake.callsOf('encode')).toHaveLength(2);
    expect(limitsOf(fake)).toEqual([expect.closeTo(-1.5, 4), expect.closeTo(-2.2, 4)]);
    expect(result).toMatchObject({ encodes: 2, truePeakDbtp: -1.1, warnings: [] });
    expect(result.limiterDbtp).toBeCloseTo(-2.2, 9);
    // The loudness is not corrected again.
    expect(fake.calls.map((call) => call.kind).slice(-5)).toEqual(['encode', 'verify', 'limit', 'encode', 'verify']);
  });

  it('always over it: exactly 4 encodes, then peak_over_limit', async () => {
    const folder = project();
    const fake = fakeFfmpeg({ levels: { verify: [{ peakDb: -0.9 }] } });
    const error = await prepareAudio(folder.assembly, contextOf(fake, folder)).catch((e: unknown) => e);
    expect(error).toEqual(failure('peak_over_limit'));
    expect((error as Error).message).toContain('-0.9 dBTP');
    expect((error as Error).message).toContain('-1 dBTP');
    expect(fake.callsOf('encode')).toHaveLength(4);
    expect(limitsOf(fake)).toEqual([-1.5, -1.6, -1.7, -1.8].map((db): unknown => expect.closeTo(db, 4)));
  });

  it('the loudness correction runs at most twice', async () => {
    const { fake, result } = await prepare({ levels: {
      'mix measurement': [{ lufs: -20 }, { lufs: -15 }, { lufs: -14.5 }, { lufs: -14.3 }],
    } });
    expect(volumesOf(fake)).toEqual([6, 7, 7.5]);
    expect(result.gainsDb.mix).toBe(7.5);
    expect(new Set(limitsOf(fake)).size).toBe(1);
  });

  it.each([[-14.2, 1], [-13.8, 1], [-14.25, 2], [-13.75, 2]])(
    'a limited mix of %d LUFS takes %i limiter runs', async (lufs, runs) => {
      const { fake } = await prepare({ levels: { 'mix measurement': [{}, { lufs }, {}] } });
      expect(fake.callsOf('limit')).toHaveLength(runs);
    });

  describe('silence', () => {
    const silent = [{ lufs: null }];

    it('a silent plugin stem gets no gain', async () => {
      const { result } = await prepare({ levels: { 'plugin measurement': silent, 'voice measurement': [{ lufs: -20 }] } });
      expect(result).toMatchObject({ gainsDb: { voice: 6, plugin: null, mix: 0 }, warnings: [] });
    });

    it('a silent voice gets no gain', async () => {
      const { result } = await prepare({ levels: { 'plugin measurement': [{ lufs: -20 }], 'voice measurement': silent } });
      expect(result).toMatchObject({ gainsDb: { voice: null, plugin: 6, mix: 0 }, warnings: [] });
    });

    it('both silent: no gain at all and no loudness warning', async () => {
      const { fake, result } = await prepare({ levels: {
        'plugin measurement': silent, 'voice measurement': silent, 'mix measurement': silent, verify: silent,
      } });
      expect(result).toEqual({
        file: 'audio.m4a', loudnessLufs: null, truePeakDbtp: null, gainsDb: { voice: null, plugin: null, mix: null },
        limiterDbtp: -1.5, encodes: 1, warnings: [],
      });
      expect(volumesOf(fake)).toEqual([0]);
    });
  });

  it.each([
    ['voice', 'voice measurement', 'the voice'], ['plugin', 'plugin measurement', 'the plugin audio'],
  ] as const)('a %s stem that needs more than 24 dB gets 24 and a warning', async (stem, kind, name) => {
    const { result } = await prepare({ levels: { [kind]: [{ lufs: -44.5 }] } });
    expect(result.gainsDb).toEqual({ voice: 0, plugin: 0, mix: 0, [stem]: 24 });
    expect(result.warnings).toHaveLength(1);
    expect(result.warnings[0]).toMatch(new RegExp(`^${name} .*30\\.5 dB.*24 dB`));
  });

  it('a stem that needs a little less than 24 dB gets it without a warning', async () => {
    const { result } = await prepare({ levels: { 'voice measurement': [{ lufs: -37.9 }] } });
    expect(result.gainsDb.voice).toBeCloseTo(23.9, 9);
    expect(result.warnings).toEqual([]);
  });

  it.each([-15.01, -12.99])('%d LUFS is more than 1 LU off: a warning with both numbers', async (lufs) => {
    const { result } = await prepare({ levels: { verify: [{ lufs }] } });
    expect(result.loudnessLufs).toBe(lufs);
    expect(result.warnings).toHaveLength(1);
    expect(result.warnings[0]).toContain(`${String(lufs)} LUFS`);
    expect(result.warnings[0]).toContain('-14 LUFS');
  });

  it.each([-15, -13])('%d LUFS is not more than 1 LU off', async (lufs) => {
    expect((await prepare({ levels: { verify: [{ lufs }] } })).result.warnings).toEqual([]);
  });

  it('the stems are those of mix.ts, over every block and every recording', async () => {
    const { assembly: { audio }, projectDir, work } = await prepare(
      { levels: { 'plugin measurement': [{ lufs: -20 }], 'voice measurement': [{ lufs: -11 }] } },
      (assembly) => {
        const second = assembly.audio.plugin[1];
        if (second !== undefined) Object.assign(second, { sourceRate: 48_000, fromSample: 48_000, toSample: 86_400 });
      });
    const recordings = new Map([[CUTOFF, await wavOf(projectDir, CUTOFF)], [ENVELOPE, await wavOf(projectDir, ENVELOPE)]]);
    const source = (file: string): WavData => {
      const wav = recordings.get(file);
      if (wav === undefined) throw new Error(file);
      return wav;
    };
    const plugin = pluginBlock(audio.plugin, source, 0, audio.totalSamples);
    expect(plugin.some((sample) => sample !== 0)).toBe(true);
    expect(firstDifference(samplesOf(work, 'plugin.f32'), plugin)).toBe(-1);

    const voice = new Float32Array(audio.totalSamples * 2);
    voice.set((await wavOf(projectDir, audio.voice.file)).samples, audio.voice.atSample * 2);
    const mix = mixBlock(voice, plugin, { voiceDb: -3, pluginDb: 6 }, audio.gainCurve, 0);
    expect(firstDifference(samplesOf(work, 'mix.f32'), mix)).toBe(-1);
  });

  it('the voice may start anywhere in a block', async () => {
    const at = 50_001;
    const { projectDir, work, assembly: { audio } } = await prepare({ levels: { 'voice measurement': [{ lufs: -14 }] } },
      (assembly) => {
        assembly.audio.voice.atSample = at;
        assembly.audio.plugin = [];
      });
    const track = (await wavOf(projectDir, audio.voice.file)).samples;
    const mix = samplesOf(work, 'mix.f32');
    expect(mix).toHaveLength(audio.totalSamples * 2);
    expect(mix.subarray(0, at * 2).every((sample) => sample === 0)).toBe(true);
    expect(firstDifference(mix.subarray(at * 2, at * 2 + track.length), track)).toBe(-1);
    expect(mix.subarray(at * 2 + track.length).every((sample) => sample === 0)).toBe(true);
  });

  it('the track of the longest run, a file over 2 GiB, is mixed', async () => {
    const folder = project('project', (assembly) => {
      assembly.audio.plugin = [];
    });
    const { voice, totalSamples } = folder.assembly.audio;
    const track = path.join(folder.projectDir, voice.file);
    const frames = LIMITS.runDurationMsMax * 48;
    const header = floatWavHeader(2, 48_000, frames);
    fs.writeFileSync(track, header);
    fs.appendFileSync(track, new Uint8Array(Float32Array.of(0.25, -0.5).buffer));
    fs.truncateSync(track, header.length + frames * 8); // the rest is silence; the test writes none of it
    expect(fs.statSync(track).size).toBeGreaterThan(2 ** 31);

    await prepareAudio(folder.assembly, contextOf(fakeFfmpeg({ levels: { 'voice measurement': [{ lufs: -14 }] } }), folder));
    const mix = samplesOf(folder.work, 'mix.f32');
    expect(mix).toHaveLength(totalSamples * 2);
    expect([...mix.subarray(voice.atSample * 2, voice.atSample * 2 + 3)]).toEqual([0.25, -0.5, 0]);
  });

  it('the plugin stem handed to the measurement is the same with a lowering of 0 and of 40 dB', async () => {
    const run = async (loweringDb: number): Promise<{ readonly measured: Float32Array; readonly mix: Float32Array }> => {
      const folder = project(`lowered-${String(loweringDb)}`, ({ audio, settings }) => {
        settings.loweringDb = loweringDb;
        for (const point of audio.gainCurve) if (point.db !== 0) point.db = 0 - loweringDb;
      });
      let measured = new Float32Array();
      const fake = fakeFfmpeg({ on: { 'plugin measurement': (call) => {
        measured = new Float32Array(samplesOf(call.cwd, after(call, '-i')));
        return undefined;
      } } });
      await prepareAudio(folder.assembly, contextOf(fake, folder));
      return { measured, mix: samplesOf(folder.work, 'mix.f32') };
    };
    const none = await run(0);
    const much = await run(40);
    expect(none.measured.some((sample) => sample !== 0)).toBe(true);
    expect(firstDifference(none.measured, much.measured)).toBe(-1);
    expect(firstDifference(none.mix, much.mix)).toBeGreaterThan(-1);
  });

  it('two voices 6 dB apart stay 6 dB apart', async () => {
    const folder = project('project', (assembly) => {
      assembly.audio.plugin = [];
    });
    const { voice, totalSamples } = folder.assembly.audio;
    /** The second voice, from 2716 ms of the video on, has half the level of the first one. */
    const second = 130_368 - voice.atSample;
    const level = (n: number): number => (n < second ? 0.2 : 0.1);
    writeFloatWav(path.join(folder.projectDir, voice.file), {
      sampleRate: 48_000, frames: totalSamples - voice.atSample, channels: [level, level],
    });
    await prepareAudio(folder.assembly, contextOf(fakeFfmpeg({ levels: { 'voice measurement': [{ lufs: -20 }] } }), folder));

    const mix = samplesOf(folder.work, 'mix.f32');
    const at = (n: number): number => mix[(voice.atSample + n) * 2] ?? NaN;
    expect(at(second - 1)).toBeCloseTo(0.2 * 10 ** (6 / 20), 6);
    expect(at(second)).toBeCloseTo(0.1 * 10 ** (6 / 20), 6);
    expect(at(second - 1) / at(second)).toBeCloseTo(2, 6);
  });

  describe('recordings of other rates', () => {
    it('a 44.1 kHz recording gets one resample call, also with two parts, and a 48 kHz one none', async () => {
      const { fake, work, assembly: { audio } } = await prepare({}, (assembly) => {
        const part = assembly.audio.plugin[1];
        if (part === undefined) return;
        assembly.audio.plugin.splice(1, 1, { ...part, toSample: 61_740, samples: 19_200 },
          { ...part, fromSample: 61_740, atSample: 154_368, samples: 19_200 });
      });
      const calls = fake.callsOf('resample');
      expect(calls).toHaveLength(1);
      expect(calls.map((call) => [after(call, '-i'), filterOf(call)])).toEqual([[`../../${ENVELOPE}`, 'aresample=48000']]);

      // The converted samples are the stem's, in both channels (the recording is mono).
      const stem = samplesOf(work, 'plugin.f32');
      const middle = 160_000;
      const part = audio.plugin[2];
      expect(part?.channels).toBe(1);
      const converted = samplesOf(work, calls[0]?.args.at(-1) ?? '');
      const expected = converted[67_200 + middle - 154_368] ?? NaN; // sample 61740 at 44.1 kHz is sample 67200 at 48 kHz
      expect(expected).not.toBe(0);
      expect([stem[middle * 2], stem[middle * 2 + 1]]).toEqual([expected, expected]);
    });

    it('two 48 kHz recordings get none', async () => {
      const { fake } = await prepare({}, (assembly) => {
        for (const part of assembly.audio.plugin) part.sourceRate = 48_000;
      });
      expect(fake.callsOf('resample')).toEqual([]);
    });
  });

  it('the arguments', async () => {
    const { fake, work } = await prepare({ levels: {
      'mix measurement': [{ lufs: -20 }, { lufs: -15 }, {}], verify: [{ peakDb: 0 }, {}],
    } });
    expect(new Set(fake.calls.map((call) => call.kind))).toEqual(new Set([
      'resample', 'plugin measurement', 'voice measurement', 'mix measurement', 'limit', 'encode', 'verify']));
    for (const { exe, cwd, env, args } of fake.calls) {
      expect({ exe, cwd, env }).toEqual({ exe: 'C:/tools/ffmpeg.exe', cwd: work, env: { MARK: 'env' } });
      expect(args.slice(0, 7)).toEqual(['-hide_banner', '-nostdin', '-y', '-v', 'error', '-progress', 'pipe:1']);
      // One input each; the whitelist is an option of the input that follows it.
      expect(args.filter((arg) => arg === '-i')).toHaveLength(1);
      expect(args.slice(7, 9)).toEqual(['-protocol_whitelist', 'file']);
      expect(args.indexOf('-i')).toBeGreaterThan(8);
    }

    const measuring = fake.calls.filter((call) => call.args.some((arg) => arg.includes('stats_file')));
    expect(measuring).toHaveLength(7);
    for (const call of measuring) {
      const loudnorm = filterOf(call).split(',').filter((filter) => filter.startsWith('loudnorm='));
      expect(loudnorm).toEqual([expect.stringMatching(/:linear=true:.*:print_format=json:stats_file=\w+\.json$/)]);
      // Only the measurement of the encoded audio is one whose peak is a true peak.
      expect(filterOf(call).startsWith('aresample=192000,')).toBe(call.kind === 'verify');
      expect(call.kind === 'verify').toBe(after(call, '-i') === 'audio.m4a');
    }
    expect(fake.callsOf('voice measurement').map((call) => after(call, '-i'))).toEqual(['../../media/narration.wav']);

    for (const call of fake.callsOf('limit')) {
      expect(filterOf(call)).toMatch(
        /^volume=-?\d+\.\d+dB,aresample=192000,alimiter=limit=0\.\d+:level=0:latency=1,aresample=48000$/);
      expect(after(call, '-i')).toBe('mix.f32');
    }
    for (const { args } of fake.callsOf('encode')) {
      expect(args.slice(args.indexOf('-i'))).toEqual(['-i', 'limited.f32', '-c:a', 'aac', '-b:a', '256000', 'audio.m4a']);
    }
  });

  // specs/krate-demo-phase22/plan.md section 3.8, PD13. Without `editList` the call is that of 'the arguments' above.
  it('without an edit list the encode, and nothing else, leaves out the samples the encoder adds', async () => {
    const levels = { verify: [{ peakDb: 0 }, {}] };
    const { fake } = await prepare({ levels }, ({ format }) => {
      Object.assign(format, { editList: false, audioBitRate: 128_000 });
    });
    const encodes = fake.callsOf('encode');
    expect(encodes).toHaveLength(2);
    for (const { args } of encodes) {
      expect(args.slice(args.indexOf('-i'))).toEqual(['-i', 'limited.f32', '-af', 'atrim=start_sample=1024,asetpts=N/SR/TB',
        '-c:a', 'aac', '-b:a', '128000', 'audio.m4a']);
    }

    const folder = project('default');
    const byDefault = fakeFfmpeg({ levels });
    await prepareAudio(folder.assembly, contextOf(byDefault, folder));
    const others = ({ calls }: FakeFfmpeg): unknown => calls.filter(({ kind }) => kind !== 'encode').map(({ args }) => args);
    expect(others(fake)).toEqual(others(byDefault));
  });

  it('only the last measurement\'s peak is read', async () => {
    const over = { peakDb: 5 };
    const { result } = await prepare({ levels: {
      'plugin measurement': [over], 'voice measurement': [over], 'mix measurement': [over], verify: [{ peakDb: -3 }],
    } });
    expect(result).toMatchObject({ encodes: 1, truePeakDbtp: -3, limiterDbtp: -1.5 });
  });

  describe('failures', () => {
    it.each<[string, Partial<ToolEnd>, AssemblyErrorCode]>([
      ['a failed exit', { exitCode: 1, stderrTail: 'Conversion failed!' }, 'tool_failed'],
      ['a stall', { ended: 'stalled' }, 'stalled'], ['a stop', { ended: 'stopped' }, 'stopped'],
      ['a tool that did not start', { ended: 'not_started' }, 'tool_failed'],
    ])('%s ends the preparation, in every kind of call', async (_name, end, code) => {
      const kinds = ['resample', 'plugin measurement', 'voice measurement', 'mix measurement', 'limit', 'encode', 'verify'] as const;
      for (const kind of kinds) {
        const folder = project(kind.replace(' ', '-'));
        const fake = fakeFfmpeg({ on: { [kind]: () => end } });
        await expect(prepareAudio(folder.assembly, contextOf(fake, folder)), kind).rejects.toEqual(failure(code));
        expect(fake.callsOf(kind), kind).toHaveLength(1);
      }
    });

    it('the other stem\'s measurement has ended when the first one\'s failure is reported', async () => {
      const folder = project();
      let ended = false;
      const fake = fakeFfmpeg({ on: {
        'plugin measurement': () => ({ exitCode: 1 }),
        'voice measurement': async () => {
          for (let i = 0; i < 20; i += 1) {
            await new Promise<void>((resolve) => {
              setImmediate(resolve);
            });
          }
          ended = true;
          return undefined;
        },
      } });
      await expect(prepareAudio(folder.assembly, contextOf(fake, folder))).rejects.toEqual(failure('tool_failed'));
      expect(ended).toBe(true);
    });

    it('a measurement FFmpeg did not write is tool_failed', async () => {
      const folder = project();
      const fake = fakeFfmpeg();
      const ctx = contextOf(fake, folder, { run: async (job, clock) => {
        const end = await fake.run(job, clock);
        fs.rmSync(path.join(folder.work, 'mix.json'), { force: true });
        return end;
      } });
      await expect(prepareAudio(folder.assembly, ctx)).rejects.toEqual(failure('tool_failed'));
    });

    it.each([
      ['plugin.f32', 'writeFile'], ['plugin.f32', 'append'], ['mix.f32', 'writeFile'], ['mix.f32', 'append'],
    ] as const)('a failed write of %s (%s) is write_failed and names the file', async (file, operation) => {
      const folder = project();
      const ctx = contextOf(fakeFfmpeg(), folder, { fs: { ...nodeRenderFs,
        [operation]: (target: string, data: Uint8Array): Promise<void> => (path.basename(target) === file
          ? Promise.reject(new Error('ENOSPC: no space left on device')) : nodeRenderFs[operation](target, data)) } });
      const error = await prepareAudio(folder.assembly, ctx).catch((e: unknown) => e);
      expect(error).toEqual(failure('write_failed'));
      expect((error as Error).message).toContain(`render/.work/${file}`);
      expect((error as Error).message).toContain('ENOSPC');
    });

    it.each<[string, string, (file: string) => void]>([
      ['a missing recording', CUTOFF, (file) => {
        fs.rmSync(file);
      }],
      ['a recording of another rate', CUTOFF, (file) => {
        writeFloatWav(file, { sampleRate: 96_000, frames: 100, channels: [() => 0, () => 0] });
      }],
      ['a narration track with one channel', 'media/narration.wav', (file) => {
        writeFloatWav(file, { sampleRate: 48_000, frames: 100, channels: [() => 0] });
      }],
    ])('%s is input_changed and is named', async (_name, file, change) => {
      const folder = project();
      change(path.join(folder.projectDir, file));
      const error = await prepareAudio(folder.assembly, contextOf(fakeFfmpeg(), folder)).catch((e: unknown) => e);
      expect(error).toEqual(failure('input_changed'));
      expect((error as Error).message).toContain(file);
    });
  });
});
