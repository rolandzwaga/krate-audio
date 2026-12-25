// A project folder that holds only what the renderer reads: `render/assembly.json` and the media files it names
// (specs/krate-demo-phase15/tasks.md T016). The assembly is written by hand against plan section 4.2, not by `build()`.
// Nothing here may import `vitest`: a plain Node process uses this file too (tasks.md T063, lane T15).

import * as fs from 'node:fs';
import * as path from 'node:path';

import type { Assembly } from '../../src/assembly/index.ts';
import { floatWavHeader } from '../../src/narration/wav-writer.ts';
import { canonicalJson } from '../../src/project/canonical.ts';
import { sha256Hex } from '../../src/project/hash.ts';

export type Draft<T> = { -readonly [K in keyof T]: Draft<T[K]> };

export const ASSEMBLY_PATH = 'render/assembly.json';

export interface AssemblyFolder {
  /** Absolute. */
  readonly projectDir: string;
  /** As written to `ASSEMBLY_PATH`. */
  readonly assembly: Assembly;
}

const TRACK = 'media/narration.wav';
const CUTOFF = 'media/segments/cutoff';
const ENVELOPE = 'media/segments/envelope';

/**
 * 4516 ms at 60 fps, times on the video's timeline:
 *
 *     0 to 1000     opening title
 *     1000 to 2200  segment `cutoff`: 960 x 600, 48 kHz stereo, content from sample 48000, pre-roll offset -198.19 ms
 *     2200 to 2716  gap: its last content frame, held
 *     2716 to 3516  segment `envelope`: 1280 x 720, 44.1 kHz mono, content from sample 44100, pre-roll offset -112.85 ms
 *     3516 to 4516  closing card
 *
 * The voice speaks from 1000 to 2300 and from 2716 to 3300, one interval for the gain curve. The two chapters are the
 * two segments; the cards belong to the chapter beside them (`build()` gives each card a chapter of its own).
 */
function handMadeAssembly(): Draft<Assembly> {
  const cutoff = { file: `${CUTOFF}/screen-recording.mkv`, sourceFrameRate: 60,
    placement: { x: 240, y: 90, width: 1440, height: 900 } };
  const envelope = { file: `${ENVELOPE}/screen-recording.mkv`, sourceFrameRate: 60,
    placement: { x: 320, y: 180, width: 1280, height: 720 } };
  return {
    schemaVersion: 1,
    format: {
      width: 1920, height: 1080, frameRate: 60, videoCodec: 'h264', videoPreset: 'medium', crf: 18, audioCodec: 'aac',
      audioRate: 48_000, audioBitRate: 256_000,
    },
    totalFrames: 271,
    background: '#141414',
    files: [], // `writeAssemblyFolder` fills them in
    pieces: [
      { kind: 'card', fromFrame: 0, frames: 60 },
      { kind: 'run', fromFrame: 60, frames: 72, ...cutoff, sourceFrom: 48, sourceFrames: 72 },
      { kind: 'held', fromFrame: 132, frames: 31, ...cutoff, sourceFrame: 119 },
      { kind: 'run', fromFrame: 163, frames: 48, ...envelope, sourceFrom: 53, sourceFrames: 48 },
      { kind: 'card', fromFrame: 211, frames: 60 },
    ],
    font: 'Segoe UI',
    texts: [
      { role: 'opening_title', size: 96, x: 960, y: 540, lines: ['Two sounds from', 'one oscillator'],
        fromFrame: 0, toFrame: 60, fadeMs: 0 },
      { role: 'section_title', size: 38, x: 960, y: 45, lines: ['Filter = cutoff; #1'],
        fromFrame: 60, toFrame: 120, fadeMs: 200 },
      { role: 'section_title', size: 38, x: 960, y: 45, lines: ['The envelope'],
        fromFrame: 163, toFrame: 211, fadeMs: 200 },
      { role: 'closing_line', size: 56, x: 960, y: 498, lines: ['Example Synth'], fromFrame: 211, toFrame: 271, fadeMs: 0 },
      { role: 'closing_line', size: 56, x: 960, y: 582, lines: ['Example Vendor'], fromFrame: 211, toFrame: 271, fadeMs: 0 },
      { role: 'subtitle', size: 40, x: 960, y: 1035, lines: ['The cutoff opens slowly.'],
        fromFrame: 60, toFrame: 138, fadeMs: 0 },
      { role: 'subtitle', size: 40, x: 960, y: 1035, lines: ['Now the envelope does the same,', 'once for every note.'],
        fromFrame: 163, toFrame: 198, fadeMs: 0 },
    ],
    cues: [
      { narrationSegmentId: 'n-cutoff', startMs: 1000, endMs: 2300, lines: ['The cutoff opens slowly.'] },
      { narrationSegmentId: 'n-envelope', startMs: 2716, endMs: 3300,
        lines: ['Now the envelope does the same,', 'once for every note.'] },
    ],
    chapters: [
      { title: 'Filter = cutoff; #1', startMs: 0, endMs: 2716 },
      { title: 'The envelope', startMs: 2716, endMs: 4516 },
    ],
    audio: {
      totalSamples: 216_768,
      voice: { file: TRACK, atSample: 48_000 },
      plugin: [
        { file: `${CUTOFF}/plugin-audio.wav`, sourceRate: 48_000, channels: 2, fromSample: 48_000, toSample: 105_600,
          atSample: 48_000, samples: 57_600 },
        { file: `${ENVELOPE}/plugin-audio.wav`, sourceRate: 44_100, channels: 1, fromSample: 44_100, toSample: 79_380,
          atSample: 130_368, samples: 38_400 },
      ],
      joinFadeMs: 5,
      gainCurve: [
        { atSample: 38_400, db: 0 }, { atSample: 48_000, db: -12 }, { atSample: 158_399, db: -12 }, { atSample: 182_399, db: 0 },
      ],
      maxStemGainDb: 24,
    },
    settings: {
      openingTitleMs: 1000, closingCardMs: 1000, sectionTitleMs: 1000, closingLines: ['Example Synth', 'Example Vendor'],
      drawSubtitles: true, voiceLevelDb: 0, pluginLevelDb: 0, loweringDb: 12, targetLufs: -14, truePeakDbtp: -1,
      output: { size: { width: 1920, height: 1080 }, frameRate: 60, codec: 'h264' },
    },
  };
}

/** A float WAV of a tone, silent where `audible` says so. */
function toneWav(rate: number, channels: number, frames: number, frequencyHz: number,
  audible: (frame: number) => boolean = () => true): Uint8Array {
  if (channels !== 1 && channels !== 2) throw new Error(`toneWav: ${String(channels)} channels`);
  const samples = new Float32Array(frames * channels);
  for (let n = 0; n < frames; n += 1) {
    if (audible(n)) samples.fill(0.1 * Math.sin((2 * Math.PI * frequencyHz * n) / rate), n * channels, (n + 1) * channels);
  }
  return Buffer.concat([floatWavHeader(channels, rate, frames), new Uint8Array(samples.buffer)]);
}

/** The bytes of every file the assembly names, by path. */
function mediaOf(assembly: Assembly): ReadonlyMap<string, Uint8Array> {
  const { audio, cues, pieces, settings } = assembly;
  const media = new Map<string, Uint8Array>();
  for (const piece of pieces) {
    // The first four bytes are Matroska's EBML ID; no gate case decodes the file.
    if (piece.kind !== 'card') media.set(piece.file, Buffer.concat([Buffer.from('1a45dfa3', 'hex'), Buffer.from(piece.file)]));
  }
  audio.plugin.forEach(({ file, sourceRate, channels }, i) => {
    const end = Math.max(...audio.plugin.filter((part) => part.file === file).map((part) => part.toSample));
    // A tenth of a second goes on after the content.
    media.set(file, toneWav(sourceRate, channels, end + Math.round(sourceRate / 10), 220 * (i + 1)));
  });
  const { file, atSample } = audio.voice;
  const spoken = (frame: number): boolean =>
    cues.some((cue) => frame + atSample >= cue.startMs * 48 && frame + atSample < cue.endMs * 48);
  media.set(file, toneWav(48_000, 2, audio.totalSamples - settings.closingCardMs * 48 - atSample, 1000, spoken));
  return media;
}

/**
 * Writes the folder into `root`. `change` edits the assembly first: the media files are then made for what it names
 * (path, rate, channels, length), and `files` always follows from them.
 */
export function writeAssemblyFolder(root: string, change?: (assembly: Draft<Assembly>) => void): AssemblyFolder {
  const assembly = handMadeAssembly();
  change?.(assembly);
  const media = mediaOf(assembly);
  assembly.files = [...media.keys()].sort().map((file) => ({ path: file, sha256: sha256Hex(media.get(file) ?? '') }));

  const write = (relative: string, data: string | Uint8Array): void => {
    const target = path.join(root, ...relative.split('/'));
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.writeFileSync(target, data);
  };
  for (const [file, bytes] of media) write(file, bytes);
  write(ASSEMBLY_PATH, canonicalJson(assembly));
  return { projectDir: root, assembly };
}
