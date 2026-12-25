// Importing voice files (specs/krate-demo-phase14/tasks.md T042; plan section 3.9; spec SC-003, SC-005, the voice half of
// SC-013, FR-008 to FR-017): `importVoice` over the fake audio tool, judged by what it leaves on disk and by the
// project's own voice states. The refusals are in narration-import-refusals.test.ts.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { readWav } from '../../src/capture/wav.ts';
import { importVoice, measureVoice } from '../../src/narration/import.ts';
import type { ImportVoiceOptions, ImportVoiceResult, NarrationProject } from '../../src/narration/index.ts';
import { readVoiceAsset, voiceStates } from '../../src/narration/voice-asset.ts';
import type { VoiceAssetRecord } from '../../src/narration/voice-asset.ts';
import { nodeNarrationFs } from '../../src/narration/wav-writer.ts';
import type { NarrationFs } from '../../src/narration/wav-writer.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { fakeAudioTool, fakeVoice, tone } from '../helpers/fake-audio-tool.ts';
import type { FakeAudioTool, FakeVoice } from '../helpers/fake-audio-tool.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationSegmentOptions, NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-import-');

const IDS = ['first', 'second', 'third'] as const;
const NO_VOICES: readonly NarrationSegmentOptions[] =
  IDS.map((id) => ({ id, voice: { state: 'missing' }, recording: false }));
const WITH_VOICES: readonly NarrationSegmentOptions[] = IDS.map((id) => ({ id, recording: false }));

type Imported = Extract<ImportVoiceResult, { readonly kind: 'imported' }>;

const sha256 = (data: string | Uint8Array): string => createHash('sha256').update(data).digest('hex');
const sourceDir = (): string => path.join(temp.path, 'recordings');

/** tasks.md correction 11: the tools exist and are never started. */
function toolEnv(): NodeJS.ProcessEnv {
  const dir = path.join(temp.path, 'tools');
  fs.mkdirSync(dir, { recursive: true });
  for (const name of ['ffmpeg.exe', 'ffprobe.exe']) fs.writeFileSync(path.join(dir, name), '');
  return { KRATE_DEMO_FFMPEG: dir };
}

/** The user's folder with exactly these files; the fake tool answers by name, so any bytes do. */
function recordings(files: Readonly<Record<string, string>>): void {
  fs.rmSync(sourceDir(), { recursive: true, force: true });
  fs.mkdirSync(sourceDir());
  for (const [name, bytes] of Object.entries(files)) fs.writeFileSync(path.join(sourceDir(), name), bytes);
}

interface RunOptions {
  readonly tool?: FakeAudioTool;
  readonly fs?: NarrationFs;
  readonly confirmText?: readonly string[];
  readonly beginWrite?: ImportVoiceOptions['beginWrite'];
}

type Voices = Readonly<Record<string, FakeVoice>>;

/** Imports the folder; `voices` is what the fake tool answers per file name. */
async function run(project: NarrationTestProject, voices: Voices, options: RunOptions = {}): Promise<ImportVoiceResult> {
  return importVoice(await project.open(), {
    fromDir: sourceDir(), confirmText: options.confirmText ?? [], env: toolEnv(),
    beginWrite: options.beginWrite ?? (() => project.open()),
  }, { runTool: (options.tool ?? fakeAudioTool(voices)).run, fs: options.fs ?? nodeNarrationFs });
}

async function imported(project: NarrationTestProject, voices: Voices, options: RunOptions = {}): Promise<Imported> {
  const result = await run(project, voices, options);
  if (result.kind !== 'imported') throw new Error(`not imported: ${JSON.stringify(result)}`);
  return result;
}

const inProject = (project: NarrationTestProject, relative: string): string =>
  path.join(project.dir, ...relative.split('/'));
const recordOf = (project: NarrationTestProject, id: string): VoiceAssetRecord =>
  readVoiceAsset(fs.readFileSync(inProject(project, `voice/${id}.json`), 'utf8'));
const hashOf = (project: NarrationTestProject, relative: string): string =>
  sha256(fs.readFileSync(inProject(project, relative)));

async function states(project: NarrationTestProject): Promise<readonly string[]> {
  return [...(await voiceStates(await project.open())).values()].map((s) => s.state);
}

const idsOf = (list: readonly { readonly narrationSegmentId: string }[]): readonly string[] =>
  list.map((v) => v.narrationSegmentId);
const voiceKeys = (project: NarrationProject): readonly (string | undefined)[] =>
  project.pm.entries().filter((e) => e.kind === 'voice-audio').map((e) => e.key);
const temporaryFiles = (project: NarrationTestProject): readonly string[] =>
  fs.readdirSync(inProject(project, 'voice')).filter((name) => name.endsWith('.tmp'));

/** `leadMs` of silence, a tone of `toneMs`, `trailMs` of silence; mono, 48 kHz. */
function speech(leadMs: number, toneMs: number, trailMs: number, amplitude: number): Float32Array {
  const samples = new Float32Array((leadMs + toneMs + trailMs) * 48);
  samples.set(tone(toneMs, 1, amplitude), leadMs * 48);
  return samples;
}

const failure = (code: string): Error => Object.assign(new Error(`${code}: injected`), { code });

/** The real file system whose rename onto the file `name` always fails with `code`. */
function renameFails(name: string, code: string): NarrationFs {
  return {
    ...nodeNarrationFs,
    rename: (from, to) => path.basename(to) === name ? Promise.reject(failure(code)) : nodeNarrationFs.rename(from, to),
  };
}

describe('measureVoice (FR-012)', () => {
  it('judges silence over every channel, and a sound under -60 dBFS is silence', () => {
    const frames = 4800;
    const samples = new Float32Array(frames * 2).fill(0.0009);
    samples[480 * 2 + 1] = -0.5; // the right channel starts at 10 ms
    samples[4319 * 2] = 0.25; //    the left channel ends at 90 ms
    expect(measureVoice(samples, 2)).toEqual({
      ok: true, frames, durationMs: 100, leadingSilenceMs: 10, trailingSilenceMs: 10,
      peakDbfs: expect.closeTo(-6.0206, 3) as number,
    });
  });

  it.each([
    ['no samples', new Float32Array(0)],
    ['only silence', new Float32Array(480).fill(0.0009)],
    ['a NaN', Float32Array.of(0.5, NaN, 0.5)],
    ['an infinity', Float32Array.of(0.5, 0.5, -Infinity)],
  ])('voice_empty: %s', (_name, samples) => {
    expect(measureVoice(samples, 1)).toMatchObject({ ok: false, reason: 'voice_empty' });
  });
});

describe('SC-003 the import record', () => {
  it('records length, silence and peak', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1', 'second_voice.flac': '2', 'third_voice.mp3': '3' });
    const cases = [
      { id: 'first_voice', file: 'first_voice.wav', lead: 0, tone: 1250, trail: 0, amplitude: 0.5 },
      { id: 'second_voice', file: 'second_voice.flac', lead: 120, tone: 2000, trail: 340, amplitude: 0.1 },
      { id: 'third_voice', file: 'third_voice.mp3', lead: 25, tone: 777, trail: 60, amplitude: 0.9 },
    ];
    const samplesOf = (c: (typeof cases)[number]): Float32Array => speech(c.lead, c.tone, c.trail, c.amplitude);
    const result = await imported(project, Object.fromEntries(cases.map((c) => [c.file, fakeVoice(samplesOf(c))])));

    expect(result.imported).toHaveLength(3);
    for (const [index, c] of cases.entries()) {
      const length = c.lead + c.tone + c.trail;
      const record = recordOf(project, c.id);
      expect(Math.abs(record.wav.durationMs - length)).toBeLessThanOrEqual(10);
      expect(Math.abs(record.measured.leadingSilenceMs - c.lead)).toBeLessThanOrEqual(1);
      expect(Math.abs(record.measured.trailingSilenceMs - c.trail)).toBeLessThanOrEqual(1);
      expect(Math.abs(record.measured.peakDbfs - 20 * Math.log10(c.amplitude))).toBeLessThanOrEqual(0.1);
      expect(result.imported[index]).toEqual({
        narrationSegmentId: c.id, fileName: c.file, durationMs: record.wav.durationMs, estimatedDurationMs: 3000,
      });

      const read = await readWav(inProject(project, `voice/${c.id}.wav`));
      if (!read.ok) throw new Error(read.reason);
      expect(read.wav).toMatchObject({ sampleRate: 48_000, channels: 1, frames: record.wav.frames });
      expect(Math.abs(read.wav.frames / 48 - length)).toBeLessThanOrEqual(10);
      const expected = samplesOf(c);
      expect(read.wav.samples.every((s, i) => s === expected[i])).toBe(true);
    }
    expect(await states(project)).toEqual(['current', 'current', 'current']);
    expect(result).toMatchObject({ unchanged: [], skipped: [], ignored: [], warnings: [], stillMissing: [], forgotten: [] });
  });

  it('hashes, container and codec', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'second_voice.m4a': 'the bytes of the source' });
    await imported(project, {
      'second_voice.m4a': fakeVoice(tone(500, 2), { channels: 2, container: 'mov,mp4,m4a,3gp,3g2,mj2', codec: 'aac' }),
    });
    const record = recordOf(project, 'second_voice');
    expect(record).toMatchObject({
      narrationSegmentId: 'second_voice',
      wav: { sha256: hashOf(project, 'voice/second_voice.wav'), channels: 2, frames: 24_000, durationMs: 500 },
      source: { fileName: 'second_voice.m4a', sha256: sha256('the bytes of the source'),
        container: 'mov,mp4,m4a,3gp,3g2,mj2', codec: 'aac' },
      textSha256: sha256('This is the text of second.'),
    });
    expect(record.tools.ffmpeg).toMatch(/^ffmpeg version 9\.1.*$/);
    expect(record.tools.krateDemo).toMatch(/^\d+\.\d+\.\d+$/);
  });

  it('the three warnings import anyway, and silence counts in the duration', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1', 'second_voice.wav': '2', 'third_voice.wav': '3' });
    const loud = tone(1000);
    loud[100] = 1;
    const result = await imported(project, {
      'first_voice.wav': fakeVoice(loud),
      'second_voice.wav': fakeVoice(speech(600, 1000, 0, 0.1)),
      'third_voice.wav': fakeVoice(speech(0, 1000, 600, 0.1)),
    });
    expect(result.warnings.map((w) => [w.narrationSegmentId, w.name])).toEqual([
      ['first_voice', 'voice_at_full_scale'], ['second_voice', 'voice_starts_late'], ['third_voice', 'voice_ends_with_silence'],
    ]);
    expect(result.imported.map((i) => i.durationMs)).toEqual([1000, 1600, 1600]);
    expect(await states(project)).toEqual(['current', 'current', 'current']);
  });

  it('silence of exactly 500 ms at either end gives no warning', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1' });
    const samples = new Float32Array(1100 * 48);
    samples.fill(0.1, 500 * 48, 600 * 48);
    const result = await imported(project, { 'first_voice.wav': fakeVoice(samples) });
    expect(recordOf(project, 'first_voice').measured).toMatchObject({ leadingSilenceMs: 500, trailingSilenceMs: 500 });
    expect(result.warnings).toEqual([]);
  });
});

describe('SC-005 what an import does with the folder', () => {
  it('partial folder', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'second_voice.wav': '2' });
    const result = await imported(project, { 'second_voice.wav': fakeVoice(tone(800)) });
    expect(idsOf(result.imported)).toEqual(['second_voice']);
    expect(result.stillMissing).toEqual(['first_voice', 'third_voice']);
    expect(await states(project)).toEqual(['missing', 'current', 'missing']);
  });

  it('a .WAV extension is accepted', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.WAV': '1' });
    const tool = fakeAudioTool({ 'first_voice.WAV': fakeVoice(tone(800)) });
    const result = await imported(project, {}, { tool });
    expect(result.imported.map((i) => i.fileName)).toEqual(['first_voice.WAV']);
    const args = tool.decodeCalls[0]?.args ?? [];
    expect(args[args.indexOf('-f') + 1]).toBe('wav');
    expect(args[args.indexOf('-i') + 1]).toBe(path.join(sourceDir(), 'first_voice.WAV'));
  });

  it('unchanged file keeps its modification time', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1' });
    await imported(project, { 'first_voice.wav': fakeVoice(tone(800)) });
    const files = ['voice/first_voice.wav', 'voice/first_voice.json', 'project.json'].map((f) => inProject(project, f));
    const before = files.map((f) => fs.statSync(f).mtimeMs);

    const tool = fakeAudioTool({});
    const result = await imported(project, {}, { tool });
    expect(result).toMatchObject({
      imported: [], unchanged: [{ narrationSegmentId: 'first_voice', fileName: 'first_voice.wav' }],
      stillMissing: ['second_voice', 'third_voice'],
    });
    expect(files.map((f) => fs.statSync(f).mtimeMs)).toEqual(before);
    expect(tool.calls).toEqual([]);
  });

  it('the same source is imported again when the WAV was changed by hand', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1' });
    const voices = { 'first_voice.wav': fakeVoice(tone(800)) };
    await imported(project, voices);
    fs.appendFileSync(inProject(project, 'voice/first_voice.wav'), 'changed');
    expect(await states(project)).toEqual(['unusable', 'missing', 'missing']);
    expect(idsOf((await imported(project, voices)).imported)).toEqual(['first_voice']);
    expect(await states(project)).toEqual(['current', 'missing', 'missing']);
  });

  /** Two texts changed after the import of all three; only the first was recorded again. */
  async function twoTextsChanged(): Promise<NarrationTestProject> {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1', 'second_voice.wav': '2', 'third_voice.wav': '3' });
    await imported(project, Object.fromEntries(IDS.map((id) => [`${id}_voice.wav`, fakeVoice(tone(800))])));
    await project.editText('first', 'A new text for first.');
    await project.editText('second', 'A new text for second.');
    fs.writeFileSync(path.join(sourceDir(), 'first_voice.wav'), '1, recorded again');
    return project;
  }

  it('old recording for a new text is skipped', async () => {
    const project = await twoTextsChanged();
    const wav = hashOf(project, 'voice/second_voice.wav');
    const result = await imported(project, { 'first_voice.wav': fakeVoice(tone(900)) });
    expect(idsOf(result.imported)).toEqual(['first_voice']);
    expect(result.skipped).toEqual([{ narrationSegmentId: 'second_voice', fileName: 'second_voice.wav',
      reason: 'voice_recorded_for_old_text' }]);
    expect(idsOf(result.unchanged)).toEqual(['third_voice']);
    expect(result.stillMissing).toEqual(['second_voice']);
    expect(await states(project)).toEqual(['current', 'stale', 'current']);
    expect(hashOf(project, 'voice/second_voice.wav')).toBe(wav);
  });

  it('confirmText accepts it', async () => {
    const project = await twoTextsChanged();
    const result = await imported(project, {
      'first_voice.wav': fakeVoice(tone(900)), 'second_voice.wav': fakeVoice(tone(800)),
    }, { confirmText: ['second_voice'] });
    expect(idsOf(result.imported)).toEqual(['first_voice', 'second_voice']);
    expect(result.skipped).toEqual([]);
    expect(recordOf(project, 'second_voice').textSha256).toBe(sha256('A new text for second.'));
    expect(await states(project)).toEqual(['current', 'current', 'current']);
  });

  it('an old recording is skipped also when its WAV is gone', async () => {
    const project = await twoTextsChanged();
    fs.rmSync(inProject(project, 'voice/second_voice.wav'));
    const result = await imported(project, { 'first_voice.wav': fakeVoice(tone(900)) });
    expect(idsOf(result.skipped)).toEqual(['second_voice']);
  });

  it('a folder whose only match is an old recording is no refusal', async () => {
    const project = await twoTextsChanged();
    recordings({ 'second_voice.wav': '2' });
    expect(await imported(project, {})).toMatchObject({ imported: [], unchanged: [],
      skipped: [{ narrationSegmentId: 'second_voice' }], stillMissing: ['first_voice', 'second_voice'] });
  });

  const withoutThird = (demo: DemoFile): DemoFile => ({
    ...demo, segments: demo.segments.slice(0, 2), narration: demo.narration.slice(0, 2),
  });

  it.each([
    ['with a new voice', '1, recorded again', ['first_voice'], []],
    ['when every file was unchanged', '1', [], ['first_voice']],
  ])('a removed ID is forgotten, files stay: %s', async (_name, bytes, importedIds, unchangedIds) => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1', 'third_voice.wav': '3' });
    const voices = { 'first_voice.wav': fakeVoice(tone(800)), 'third_voice.wav': fakeVoice(tone(800)) };
    await imported(project, voices);
    await project.editDemo(withoutThird);
    recordings({ 'first_voice.wav': bytes });

    const result = await imported(project, voices);
    expect(result.forgotten).toEqual(['third_voice']);
    expect(idsOf(result.imported)).toEqual(importedIds);
    expect(idsOf(result.unchanged)).toEqual(unchangedIds);
    expect(voiceKeys(await project.open())).toEqual(['first_voice']);
    expect(fs.readdirSync(inProject(project, 'voice')).sort())
      .toEqual(['first_voice.json', 'first_voice.wav', 'third_voice.json', 'third_voice.wav']);
  });

  it('other files and the script files are listed, not refused', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1', 'narration-script.txt': 't', 'narration-script.json': 'j', 'notes.md': 'n',
      'first_voice.wav.bak': 'b' });
    fs.mkdirSync(path.join(sourceDir(), 'second_voice.wav')); // a folder is no file
    const result = await imported(project, { 'first_voice.wav': fakeVoice(tone(800)) });
    expect(result.ignored).toEqual(['first_voice.wav.bak', 'narration-script.json', 'narration-script.txt', 'notes.md']);
    expect(idsOf(result.imported)).toEqual(['first_voice']);
  });
});

describe('a failed step (FR-015, PD10, SC-013)', () => {
  const ALL: Voices = Object.fromEntries(IDS.map((id) => [`${id}_voice.wav`, fakeVoice(tone(800))]));
  const allRecordings = (): void => {
    recordings({ 'first_voice.wav': '1', 'second_voice.wav': '2', 'third_voice.wav': '3' });
  };

  it('a failure between WAV and record', async () => {
    const project = await buildNarrationProject(temp.path, WITH_VOICES);
    const third = hashOf(project, 'voice/third_voice.wav');
    allRecordings();
    const result = await run(project, ALL, { fs: renameFails('second_voice.json', 'EIO') });
    expect(result).toEqual({
      kind: 'stopped', replaced: ['first_voice'], notReplaced: ['second_voice', 'third_voice'],
      message: expect.stringMatching(/^voice_write_failed: second_voice\.json could not be written: .*EIO/) as string,
    });
    expect(await states(project)).toEqual(['current', 'unusable', 'current']);
    expect(recordOf(project, 'first_voice').source.sha256).toBe(sha256('1'));
    expect(hashOf(project, 'voice/third_voice.wav')).toBe(third);
    expect(temporaryFiles(project)).toEqual([]);

    // The same folder again repairs it.
    expect(idsOf((await imported(project, ALL)).imported)).toEqual(['second_voice', 'third_voice']);
    expect(await states(project)).toEqual(['current', 'current', 'current']);
  });

  it('a failure between WAV and record of a first import leaves the voice missing', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    allRecordings();
    const result = await run(project, ALL, { fs: renameFails('second_voice.json', 'EIO') });
    expect(result).toMatchObject({ kind: 'stopped', replaced: ['first_voice'] });
    expect(await states(project)).toEqual(['current', 'missing', 'missing']);
  });

  it('a lasting EBUSY on a voice WAV leaves the old one', async () => {
    const project = await buildNarrationProject(temp.path, WITH_VOICES);
    const files = ['voice/first_voice.wav', 'voice/first_voice.json', 'project.json'];
    const before = files.map((f) => hashOf(project, f));
    allRecordings();
    const result = await run(project, ALL, { fs: renameFails('first_voice.wav', 'EBUSY') });
    expect(result).toEqual({
      kind: 'stopped', replaced: [], notReplaced: ['first_voice', 'second_voice', 'third_voice'],
      message: expect.stringMatching(/^voice_write_failed: first_voice\.wav could not be written: .*EBUSY/) as string,
    });
    expect(files.map((f) => hashOf(project, f))).toEqual(before);
    expect(await states(project)).toEqual(['current', 'current', 'current']);
    expect(temporaryFiles(project)).toEqual([]);
  });

  it('a removed ID that cannot be forgotten: stopped, with every asset replaced', async () => {
    const project = await buildNarrationProject(temp.path, WITH_VOICES);
    await project.editDemo((demo) => ({ ...demo, segments: demo.segments.slice(0, 2), narration: demo.narration.slice(0, 2) }));
    recordings({ 'first_voice.wav': '1' });
    const result = await run(project, ALL, {
      beginWrite: async () => {
        const { pm, demo } = await project.open();
        return { demo, pm: { ...pm, forget: () => Promise.reject(failure('EIO')) } };
      },
    });
    expect(result).toEqual({ kind: 'stopped', replaced: ['first_voice'], notReplaced: [],
      message: expect.stringContaining('EIO') as string });
  });
});

describe('beginWrite', () => {
  it('is called once, after the last check and before the first write', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1', 'second_voice.wav': '2' });
    const order: string[] = [];
    const tool = fakeAudioTool({ 'first_voice.wav': fakeVoice(tone(800)), 'second_voice.wav': fakeVoice(tone(800)) },
      (_run, kind) => {
        order.push(kind);
      });
    const loggingFs: NarrationFs = {
      ...nodeNarrationFs,
      writeFile: (file, data) => {
        order.push('write');
        return nodeNarrationFs.writeFile(file, data);
      },
    };
    await imported(project, {}, {
      tool, fs: loggingFs, beginWrite: () => {
        order.push('begin');
        return project.open();
      },
    });
    expect(order.filter((o) => o === 'begin')).toHaveLength(1);
    expect(order.slice(order.lastIndexOf('decode'))).toEqual(['decode', 'begin', 'write', 'write', 'write', 'write']);
  });

  it('is called once also when nothing is new', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1' });
    await imported(project, { 'first_voice.wav': fakeVoice(tone(800)) });
    let calls = 0;
    const result = await imported(project, {}, {
      beginWrite: () => {
        calls += 1;
        return project.open();
      },
    });
    expect(idsOf(result.unchanged)).toEqual(['first_voice']);
    expect(calls).toBe(1);
  });

  it('null gives not_started and writes nothing', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1' });
    const before = hashOf(project, 'project.json');
    const result = await run(project, { 'first_voice.wav': fakeVoice(tone(800)) }, { beginWrite: () => Promise.resolve(null) });
    expect(result).toEqual({ kind: 'not_started' });
    expect(hashOf(project, 'project.json')).toBe(before);
    expect(fs.readdirSync(inProject(project, 'voice'))).toEqual([]);
  });

  it('everything afterwards goes through the project it returned', async () => {
    const project = await buildNarrationProject(temp.path, NO_VOICES);
    recordings({ 'first_voice.wav': '1' });
    const checked = await project.open();
    let returned: NarrationProject | undefined;
    const result = await importVoice(checked, {
      fromDir: sourceDir(), confirmText: [], env: toolEnv(),
      beginWrite: async () => {
        // Something else was recorded while the files were converted.
        await project.recordSegment('second');
        returned = await project.open();
        return returned;
      },
    }, { runTool: fakeAudioTool({ 'first_voice.wav': fakeVoice(tone(800)) }).run, fs: nodeNarrationFs });

    expect(result).toMatchObject({ kind: 'imported', stillMissing: ['second_voice', 'third_voice'] });
    if (returned === undefined) throw new Error('beginWrite was not called');
    expect(voiceKeys(returned)).toEqual(['first_voice']);
    expect(voiceKeys(checked)).toEqual([]);
    const kinds = (await project.open()).pm.entries().map((e) => e.kind);
    expect(kinds).toEqual(expect.arrayContaining(['execution-log', 'screen-recording', 'plugin-audio', 'voice-audio']));
  });
});
