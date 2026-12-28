// Opt-in, never a gate case: importing voice files with the real FFmpeg (specs/krate-demo-phase14/tasks.md T053; plan
// section 7; spec SC-006, FR-009, FR-011, FR-012). Collected only by vitest.narration.config.ts
// (`npm run test:narration`). The sources are tones made by FFmpeg's own `lavfi` input in the test's temporary folder.
// Without FFmpeg every case fails; none is skipped.

import { execFileSync, spawn } from 'node:child_process';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';
import { beforeEach, describe, expect, it } from 'vitest';

import { locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import { runAudioTool } from '../../src/narration/decode.ts';
import { importVoice } from '../../src/narration/import.ts';
import type { ImportVoiceResult } from '../../src/narration/index.ts';
import { readVoiceAsset } from '../../src/narration/voice-asset.ts';
import { nodeNarrationFs } from '../../src/narration/wav-writer.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** PD12: the listener lives outside apps/krate-demo/ and runs as a child process. */
const LISTENER = fileURLToPath(
  new URL('../../../../specs/krate-demo-phase14/test-support/loopback-listener.mjs', import.meta.url));
const EXTENSIONS = ['wav', 'flac', 'mp3', 'm4a'] as const;

const temp = useTempDir('krate-demo-p14-ffmpeg-');
let ffmpeg = '';
let recordings = '';

// In beforeEach and not beforeAll: Vitest reports the cases behind a failed beforeAll as skipped.
beforeEach(() => {
  const located = locateTools({ ...process.env }, fs.existsSync);
  if ('missing' in located) throw new Error(located.missing);
  ffmpeg = located.ffmpeg;
  recordings = path.join(temp.path, 'recordings');
  fs.mkdirSync(recordings);
});

const source = (name: string): string => path.join(recordings, name);

/** A 440 Hz tone; the extension of `name` chooses the container and its default codec. */
function makeTone(name: string, rate: number, ms: number, channels = 1): void {
  execFileSync(ffmpeg, ['-nostdin', '-v', 'error', '-f', 'lavfi', '-i',
    `sine=frequency=440:sample_rate=${String(rate)}:duration=${String(ms / 1000)}`, '-ac', String(channels), source(name)],
  { windowsHide: true });
}

/** Keeps the first half of the file's bytes. */
function cutInHalf(name: string): void {
  fs.truncateSync(source(name), Math.floor(fs.statSync(source(name)).size / 2));
}

/** A project whose narration segments are `<id>_voice`, none of them with a voice yet. */
const projectOf = (ids: readonly string[]): Promise<NarrationTestProject> =>
  buildNarrationProject(temp.path, ids.map((id) => ({ id, voice: { state: 'missing' }, recording: false })));

async function importRecordings(project: NarrationTestProject): Promise<ImportVoiceResult> {
  return importVoice(await project.open(), {
    fromDir: recordings, confirmText: [], env: { ...process.env }, beginWrite: () => project.open(),
  }, { runTool: runAudioTool, fs: nodeNarrationFs });
}

/** The reason per refused file; fails when the import was not refused or wrote a voice. */
async function refusedReasons(project: NarrationTestProject): Promise<Readonly<Record<string, string>>> {
  const result = await importRecordings(project);
  if (result.kind !== 'refused') throw new Error(`not refused: ${JSON.stringify(result)}`);
  for (const r of result.refusals) console.log(`${r.fileName}: ${r.reason}: ${r.detail}`);
  expect(fs.readdirSync(path.join(project.dir, 'voice'))).toEqual([]);
  return Object.fromEntries(result.refusals.map((r) => [r.fileName, r.reason]));
}

/** Runs `use` with the listener's port and gives the number of connections it then reports. */
async function connectionsDuring(use: (port: number) => Promise<void>): Promise<number> {
  const child = spawn(process.execPath, [LISTENER], { stdio: ['pipe', 'pipe', 'inherit'], windowsHide: true });
  try {
    const lines = createInterface({ input: child.stdout })[Symbol.asyncIterator]();
    const next = async (): Promise<Readonly<Record<string, unknown>>> => {
      const line = await lines.next();
      if (line.done === true) throw new Error('the listener ended without its answer');
      return JSON.parse(line.value) as Readonly<Record<string, unknown>>;
    };
    const { port } = await next();
    if (typeof port !== 'number') throw new Error('the listener named no port');
    await use(port);
    child.stdin.end();
    const { connections } = await next();
    if (typeof connections !== 'number') throw new Error('the listener named no connection count');
    return connections;
  } finally {
    child.kill();
  }
}

describe('SC-006 the real FFmpeg', () => {
  it('four formats at two rates', async () => {
    const tones = EXTENSIONS.flatMap((ext) => [
      { id: `${ext}_44100`, ext, rate: 44_100, ms: 1250 }, { id: `${ext}_48000`, ext, rate: 48_000, ms: 2000 },
    ]);
    const project = await projectOf(tones.map((t) => t.id));
    for (const t of tones) makeTone(`${t.id}_voice.${t.ext}`, t.rate, t.ms);

    expect(await importRecordings(project)).toMatchObject({ kind: 'imported', stillMissing: [] });
    for (const t of tones) {
      const { wav } = readVoiceAsset(fs.readFileSync(path.join(project.dir, 'voice', `${t.id}_voice.json`), 'utf8'));
      console.log(`${t.id}: generated ${String(t.ms)} ms, stored ${String(wav.durationMs)} ms`);
      expect(Math.abs(wav.durationMs - t.ms), t.id).toBeLessThanOrEqual(10);
    }
  });

  it('cut, text and three-channel files are refused', async () => {
    const project = await projectOf(['text', 'cut_flac', 'cut_mp3', 'cut_m4a', 'three']);
    fs.writeFileSync(source('text_voice.wav'), 'This is a text file and not a recording.\n'.repeat(100));
    for (const ext of ['flac', 'mp3', 'm4a']) {
      makeTone(`cut_${ext}_voice.${ext}`, 44_100, 5000);
      cutInHalf(`cut_${ext}_voice.${ext}`);
    }
    makeTone('three_voice.wav', 48_000, 1000, 3);

    expect(await refusedReasons(project)).toEqual({
      'text_voice.wav': 'unreadable_audio', 'cut_flac_voice.flac': 'unreadable_audio',
      'cut_mp3_voice.mp3': 'unreadable_audio', 'cut_m4a_voice.m4a': 'unreadable_audio',
      'three_voice.wav': 'unsupported_channels',
    });
  });

  it('an ffconcat list named .wav is refused', async () => {
    const project = await projectOf(['valid', 'list']);
    makeTone('valid_voice.wav', 48_000, 1000);
    fs.writeFileSync(source('list_voice.wav'), 'ffconcat version 1.0\nfile valid_voice.wav\n');

    // Only the list: the WAV it names is good. Without the forced `-f` both are imported.
    expect(await refusedReasons(project)).toEqual({ 'list_voice.wav': 'unreadable_audio' });
  });

  // A smoke test: FFmpeg 9.1 refuses such a file with or without the whitelist (spec SC-006).
  it('a playlist reaches no listener', async () => {
    const project = await projectOf(EXTENSIONS);
    const connections = await connectionsDuring(async (port) => {
      for (const ext of EXTENSIONS) {
        fs.writeFileSync(source(`${ext}_voice.${ext}`), '#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:2\n'
          + `#EXTINF:2.0,\nhttp://127.0.0.1:${String(port)}/part.ts\n#EXT-X-ENDLIST\n`);
      }
      expect(await refusedReasons(project))
        .toEqual(Object.fromEntries(EXTENSIONS.map((ext) => [`${ext}_voice.${ext}`, 'unreadable_audio'])));
    });
    expect(connections).toBe(0);
  });
});
