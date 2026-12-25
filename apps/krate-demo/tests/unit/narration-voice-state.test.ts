// The voice record's reader and the voice states (specs/krate-demo-phase14/tasks.md T031; plan section 3.10's table; spec
// FR-018, SC-016): every state from the project's own status and the record on disk.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { NarrationProject } from '../../src/narration/index.ts';
import { readVoiceAsset, voiceStates } from '../../src/narration/voice-asset.ts';
import { floatWavHeader } from '../../src/narration/wav-writer.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import type { StatusState } from '../../src/project/index.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { oneSegmentFile } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const SEGMENT = 'intro';
const VOICE = 'intro_voice';
const RECORD = `voice/${VOICE}.json`;
const FRAMES = 4800;
const DURATION_MS = 100;
const TEXT = 'This is the filter.';

function demoWith(text: string): DemoFile {
  return oneSegmentFile([{ type: 'wait', durationMs: 2000 }], { narration: { text } }) as unknown as DemoFile;
}

/** A mono 48 kHz float WAV of `FRAMES` samples, all of `value`. */
function wavBytes(value: number): Uint8Array {
  const samples = new Float32Array(FRAMES).fill(value);
  return Buffer.concat([floatWavHeader(1, 48_000, FRAMES), new Uint8Array(samples.buffer)]);
}

/** A good record for `wav`, with `members` over it. */
function recordFor(wav: Uint8Array, members: Record<string, unknown> = {}): Record<string, unknown> {
  return {
    schemaVersion: 1,
    narrationSegmentId: VOICE,
    wav: { sha256: sha256Hex(wav), frames: FRAMES, channels: 1, sampleRate: 48_000, durationMs: DURATION_MS },
    measured: { leadingSilenceMs: 0, trailingSilenceMs: 0, peakDbfs: -20 },
    source: { fileName: `${VOICE}.wav`, sha256: 'a'.repeat(64), container: 'wav', codec: 'pcm_s16le' },
    textSha256: sha256Hex(TEXT),
    tools: { ffmpeg: '9.1', krateDemo: '0.1.0' },
    ...members,
  };
}

const temp = useTempDir('krate-demo-p14-voice-');

interface VoiceProject {
  readonly built: EngineProject;
  readonly project: NarrationProject;
  readonly wav: Uint8Array;
  readonly file: (relative: string) => string;
}

/** A project of one segment whose demo file is recorded; no voice yet. */
async function projectWithoutVoice(): Promise<VoiceProject> {
  const demo = demoWith(TEXT);
  const built = await buildEngineProject(temp.path, { demo });
  await built.pm.record({ kind: 'demo-file', path: 'demo.json' });
  return { built, project: { pm: built.pm, demo }, wav: wavBytes(0.1), file: (relative) => path.join(built.dir, relative) };
}

/** The same with an imported voice: the WAV, its record, and the artifact entry. */
async function projectWithVoice(): Promise<VoiceProject> {
  const voice = await projectWithoutVoice();
  fs.writeFileSync(voice.file(`voice/${VOICE}.wav`), voice.wav);
  fs.writeFileSync(voice.file(RECORD), JSON.stringify(recordFor(voice.wav)));
  await voice.built.pm.record({ kind: 'voice-audio', key: VOICE, path: `voice/${VOICE}.wav` });
  return voice;
}

/** Edits the narration text on disk, as a new demo file would. */
function editText(voice: VoiceProject): void {
  fs.writeFileSync(voice.file('demo.json'), JSON.stringify(demoWith('This is the resonance.')));
}

async function projectState(voice: VoiceProject): Promise<StatusState | undefined> {
  const { lines } = await voice.built.pm.status();
  return lines.find((l) => l.kind === 'voice-audio' && l.key === VOICE)?.state;
}

async function stateOf(project: NarrationProject): Promise<unknown> {
  const states = await voiceStates(project);
  expect([...states.keys()]).toEqual([SEGMENT]);
  return states.get(SEGMENT);
}

const IDS = { narrationSegmentId: VOICE, demoSegmentId: SEGMENT };

describe('voiceStates (plan section 3.10, FR-018)', () => {
  it('missing: no artifact entry', async () => {
    const voice = await projectWithoutVoice();
    expect(await projectState(voice)).toBe('not-recorded');
    expect(await stateOf(voice.project)).toEqual({ ...IDS, state: 'missing' });
  });

  it('missing: no artifact entry, although a WAV and a good record lie on disk', async () => {
    const voice = await projectWithoutVoice();
    fs.writeFileSync(voice.file(`voice/${VOICE}.wav`), voice.wav);
    fs.writeFileSync(voice.file(RECORD), JSON.stringify(recordFor(voice.wav)));
    expect(await stateOf(voice.project)).toEqual({ ...IDS, state: 'missing' });
  });

  it('missing: the file was deleted', async () => {
    const voice = await projectWithVoice();
    fs.rmSync(voice.file(`voice/${VOICE}.wav`));
    expect(await projectState(voice)).toBe('missing');
    expect(await stateOf(voice.project)).toEqual({ ...IDS, state: 'missing' });
  });

  it('unusable: the WAV was changed by hand', async () => {
    const voice = await projectWithVoice();
    fs.writeFileSync(voice.file(`voice/${VOICE}.wav`), wavBytes(0.2));
    expect(await projectState(voice)).toBe('modified');
    expect(await stateOf(voice.project)).toEqual({ ...IDS, state: 'unusable', reason: 'the WAV was changed' });
  });

  const BAD_RECORDS: readonly (readonly [string, (voice: VoiceProject) => string | null, string])[] = [
    ['missing', () => null, `${RECORD} is missing`],
    ['not JSON', () => '{ "schemaVersion": 1,\n', `${RECORD} is not JSON`],
    ['of version 2', (v) => JSON.stringify(recordFor(v.wav, { schemaVersion: 2 })),
      `${RECORD} has schemaVersion 2, this build reads 1`],
    ['against the schema', (v) => JSON.stringify(recordFor(v.wav, { textSha256: 'no hash' })),
      `${RECORD} fails its schema at /textSha256: must match pattern "^[0-9a-f]{64}$"`],
    ['naming another hash', () => JSON.stringify(recordFor(wavBytes(0.2))), `${RECORD} names another WAV`],
    ['of another narration segment', (v) => JSON.stringify(recordFor(v.wav, { narrationSegmentId: 'other_voice' })),
      `${RECORD} names another narration segment, other_voice`],
  ];

  it.each(BAD_RECORDS)('unusable: a record %s', async (_name, content, reason) => {
    const voice = await projectWithVoice();
    const text = content(voice);
    if (text === null) fs.rmSync(voice.file(RECORD));
    else fs.writeFileSync(voice.file(RECORD), text);

    expect(await projectState(voice)).toBe('current');
    expect(await stateOf(voice.project)).toEqual({ ...IDS, state: 'unusable', reason });

    // The same after a text edit: a bad record wins over `stale`.
    editText(voice);
    expect(await projectState(voice)).toBe('stale');
    expect(await stateOf(voice.project)).toEqual({ ...IDS, state: 'unusable', reason });
  });

  it('stale: the text was edited; the record is given, a hash and a duration are not', async () => {
    const voice = await projectWithVoice();
    editText(voice);
    expect(await projectState(voice)).toBe('stale');
    expect(await stateOf(voice.project)).toEqual({ ...IDS, state: 'stale', record: recordFor(voice.wav) });
  });

  it('current: with the hash, the duration and the record', async () => {
    const voice = await projectWithVoice();
    expect(await projectState(voice)).toBe('current');
    expect(await stateOf(voice.project)).toEqual({
      ...IDS, state: 'current', sha256: sha256Hex(voice.wav), durationMs: DURATION_MS, record: recordFor(voice.wav),
    });
  });

  it('a status passed in is not read again', async () => {
    const voice = await projectWithVoice();
    const status = await voice.built.pm.status();
    let calls = 0;
    const pm = {
      ...voice.built.pm,
      status: () => {
        calls += 1;
        return voice.built.pm.status();
      },
    };
    expect(await stateOf({ ...voice.project, pm, status })).toMatchObject({ state: 'current' });
    expect(calls).toBe(0);
    expect(await stateOf({ ...voice.project, pm })).toMatchObject({ state: 'current' });
    expect(calls).toBe(1);
  });

  it("the importer's voiceTimings is the same without the record", async () => {
    const voice = await projectWithVoice();
    const timings = await createNarrationImporter().voiceTimings(voice.project);
    expect([...timings]).toEqual([
      [SEGMENT, { ...IDS, state: 'current', sha256: sha256Hex(voice.wav), durationMs: DURATION_MS }],
    ]);
  });
});

describe('readVoiceAsset (SC-016)', () => {
  const good = recordFor(wavBytes(0.1));

  it('reads a good record', () => {
    expect(readVoiceAsset(JSON.stringify(good))).toEqual(good);
  });

  it.each([
    ['2', { schemaVersion: 2, nothing: 'else fits version 1' }],
    ['"1"', { ...good, schemaVersion: '1' }],
    ['missing', { ...good, schemaVersion: undefined }],
  ])('checks the version before the schema: %s', (found, value) => {
    expect(() => readVoiceAsset(JSON.stringify(value)))
      .toThrow(new Error(`the voice record has schemaVersion ${found}, this build reads 1`));
  });

  it('refuses text that is not JSON, not an object or against the schema', () => {
    expect(() => readVoiceAsset('')).toThrow(new Error('the voice record is not JSON'));
    expect(() => readVoiceAsset('[]')).toThrow(new Error('the voice record is not a JSON object'));
    expect(() => readVoiceAsset(JSON.stringify({ ...good, extra: 1 })))
      .toThrow(new Error('the voice record fails its schema at /: must NOT have additional properties'));
  });
});
