// The refusals of a voice import (specs/krate-demo-phase14/tasks.md T042; plan section 3.9; spec SC-004, FR-009): one per
// reason of FR-009's table, all of them together, and in every case nothing written. The four results of
// `unreadable_audio` and the arguments are in narration-decode.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { beforeEach, describe, expect, it } from 'vitest';

import { locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import type { RunAudioTool } from '../../src/narration/decode.ts';
import { NarrationError } from '../../src/narration/errors.ts';
import { importVoice } from '../../src/narration/import.ts';
import type { ImportVoiceResult, VoiceRefusal } from '../../src/narration/index.ts';
import { nodeNarrationFs } from '../../src/narration/wav-writer.ts';
import { fakeAudioTool, fakeVoice, tone, toolOutcome } from '../helpers/fake-audio-tool.ts';
import type { FakeVoice } from '../helpers/fake-audio-tool.ts';
import { listTree } from '../helpers/listing.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-refusals-');

let project: NarrationTestProject;
let tools: string;
let recordings: string;

beforeEach(async () => {
  // `first` has a voice, so a refusal is seen to leave an asset alone.
  project = await buildNarrationProject(temp.path, [
    { id: 'first', recording: false }, { id: 'second', voice: { state: 'missing' }, recording: false },
  ]);
  tools = path.join(temp.path, 'tools');
  recordings = path.join(temp.path, 'recordings');
  for (const dir of [tools, recordings]) fs.mkdirSync(dir);
  for (const name of ['ffmpeg.exe', 'ffprobe.exe']) fs.writeFileSync(path.join(tools, name), '');
});

const good = (): FakeVoice => fakeVoice(tone(800));

const addSources = (names: readonly string[]): void => {
  for (const name of names) fs.writeFileSync(path.join(recordings, name), `source ${name}`);
};

/** Imports `fromDir`, and checks that `beginWrite` was not called and that no file changed, the user's included. */
async function attempt(fromDir: string, runTool: RunAudioTool): Promise<ImportVoiceResult> {
  const before = listTree(temp.path);
  let begun = 0;
  try {
    return await importVoice(await project.open(), {
      fromDir, confirmText: [], env: { KRATE_DEMO_FFMPEG: tools },
      beginWrite: () => {
        begun += 1;
        return project.open();
      },
    }, { runTool, fs: nodeNarrationFs });
  } finally {
    expect(begun).toBe(0);
    expect(listTree(temp.path)).toEqual(before);
  }
}

/** The refusals for a folder with the files of `voices`, which can be read, and `others`, which must not be. */
async function refusals(voices: Readonly<Record<string, FakeVoice>>,
  others: readonly string[] = []): Promise<readonly VoiceRefusal[]> {
  addSources([...Object.keys(voices), ...others]);
  const result = await attempt(recordings, fakeAudioTool(voices).run);
  if (result.kind !== 'refused') throw new Error(`not refused: ${JSON.stringify(result)}`);
  for (const { detail } of result.refusals) expect(detail).toMatch(/^[^\r\n]+$/);
  return result.refusals;
}

const named = (list: readonly VoiceRefusal[]): readonly (readonly [string, string])[] =>
  list.map((r) => [r.fileName, r.reason] as const);

describe("FR-009's reasons, each beside a good file", () => {
  it('unknown_narration_segment', async () => {
    expect(named(await refusals({ 'first_voice.wav': good() }, ['fourth_voice.wav'])))
      .toEqual([['fourth_voice.wav', 'unknown_narration_segment']]);
  });

  it('a stem in another letter case is unknown', async () => {
    const list = await refusals({ 'first_voice.wav': good() }, ['Second_Voice.wav']);
    expect(named(list)).toEqual([['Second_Voice.wav', 'unknown_narration_segment']]);
    expect(list[0]?.detail).toContain('second_voice');
  });

  it.each(['second_voice.ogg', 'second_voice'])('unsupported_format: %s', async (name) => {
    const list = await refusals({ 'first_voice.wav': good() }, [name]);
    expect(named(list)).toEqual([[name, 'unsupported_format']]);
    expect(list[0]?.detail).toContain('.wav, .flac, .mp3, .m4a');
  });

  it('ambiguous_voice_file names both files', async () => {
    expect(named(await refusals({ 'first_voice.wav': good() }, ['second_voice.wav', 'second_voice.flac']))).toEqual([
      ['second_voice.flac', 'ambiguous_voice_file'], ['second_voice.wav', 'ambiguous_voice_file'],
    ]);
  });

  it('unreadable_audio', async () => {
    const broken: FakeVoice = { ...good(), decode: toolOutcome({ exitCode: 183, stderr: 'Invalid data found' }) };
    const list = await refusals({ 'first_voice.wav': good(), 'second_voice.flac': broken });
    expect(named(list)).toEqual([['second_voice.flac', 'unreadable_audio']]);
    expect(list[0]?.detail).toContain('Invalid data found');
  });

  it('unsupported_channels', async () => {
    const voices = { 'first_voice.wav': good(), 'second_voice.wav': fakeVoice(tone(800, 3), { channels: 3 }) };
    expect(named(await refusals(voices))).toEqual([['second_voice.wav', 'unsupported_channels']]);
  });

  const withNaN = tone(800);
  withNaN[1000] = NaN;
  it.each([
    ['silent', new Float32Array(48_000)],
    ['empty', new Float32Array(0)],
    ['non-finite', withNaN],
  ])('voice_empty: %s', async (_name, samples) => {
    expect(named(await refusals({ 'first_voice.wav': good(), 'second_voice.wav': fakeVoice(samples) })))
      .toEqual([['second_voice.wav', 'voice_empty']]);
  });

  it('voice_too_long', async () => {
    expect(named(await refusals({ 'first_voice.wav': good(), 'second_voice.wav': fakeVoice(tone(120_001)) })))
      .toEqual([['second_voice.wav', 'voice_too_long']]);
  });
});

describe('the folder', () => {
  it('no matching file is refused', async () => {
    expect(named(await refusals({}, ['notes.md', 'narration-script.txt']))).toEqual([['recordings', 'no_matching_file']]);
  });

  it('an empty folder is refused', async () => {
    expect(named(await refusals({}))).toEqual([['recordings', 'no_matching_file']]);
  });

  it('a folder that does not exist is refused', async () => {
    const result = await attempt(path.join(temp.path, 'nowhere'), fakeAudioTool({}).run);
    expect(result).toMatchObject({ kind: 'refused', refusals: [{ fileName: 'nowhere', reason: 'no_matching_file' }] });
  });

  it('the other files are listed beside the refusals', async () => {
    addSources(['fourth_voice.wav', 'notes.md', 'cover.png', 'narration-script.txt']);
    expect(await attempt(recordings, fakeAudioTool({}).run)).toMatchObject({
      kind: 'refused', refusals: [{ fileName: 'fourth_voice.wav', reason: 'unknown_narration_segment' }],
      ignored: ['cover.png', 'narration-script.txt', 'notes.md'],
    });
  });

  it('the other files are listed when no file matches', async () => {
    addSources(['notes.md', 'narration-script.txt']);
    expect(await attempt(recordings, fakeAudioTool({}).run)).toMatchObject({
      kind: 'refused', refusals: [{ reason: 'no_matching_file' }], ignored: ['narration-script.txt', 'notes.md'],
    });
  });

  it('names two bad files, whichever check finds them', async () => {
    expect(named(await refusals({ 'first_voice.wav': fakeVoice(new Float32Array(480)) }, ['second_voice.ogg']))).toEqual([
      ['first_voice.wav', 'voice_empty'], ['second_voice.ogg', 'unsupported_format'],
    ]);
  });
});

describe('the tools', () => {
  async function toolsMissing(runTool: RunAudioTool): Promise<string> {
    addSources(['first_voice.wav', 'second_voice.wav']);
    const error: unknown = await attempt(recordings, runTool).catch((e: unknown) => e);
    if (!(error instanceof NarrationError)) throw new Error(`not a NarrationError: ${JSON.stringify(error)}`);
    expect(error.name_).toBe('tools_missing');
    return error.message;
  }

  it("tools missing gives locateTools' message", async () => {
    fs.rmSync(path.join(tools, 'ffprobe.exe'));
    const located = locateTools({ KRATE_DEMO_FFMPEG: tools }, fs.existsSync);
    if (!('missing' in located)) throw new Error('the tools were found');
    const tool = fakeAudioTool({});
    expect(await toolsMissing(tool.run)).toBe(located.missing);
    expect(tool.calls).toEqual([]);
  });

  it('an FFmpeg that does not run is named once, not per file', async () => {
    expect(await toolsMissing(() => Promise.resolve(toolOutcome({ exitCode: null, error: 'spawn UNKNOWN' }))))
      .toContain('spawn UNKNOWN');
  });
});
