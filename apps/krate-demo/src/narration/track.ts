// The narration track, `media/narration.wav` (specs/krate-demo-phase14/plan.md section 3.12 "Track"; spec FR-034): 48 kHz,
// 32-bit float, stereo, silent except for each voice asset at its place in the final timeline. No gain and no fade.

import * as path from 'node:path';

import { readWav } from '../capture/wav.ts';
import { expectedPath } from '../project/kinds.ts';
import type { ArtifactEntry } from '../project/index.ts';
import { NarrationError } from './errors.ts';
import type { NarrationFit, NarrationProject } from './index.ts';
import { floatWavHeader, writeBinaryAtomic } from './wav-writer.ts';
import type { NarrationFs } from './wav-writer.ts';

const RATE = 48_000;
const CHANNELS = 2;
const FRAME_BYTES = CHANNELS * 4;
/** One second of silence, written as often as needed. */
const SILENCE = new Uint8Array(RATE * FRAME_BYTES);

const framesAt = (ms: number): number => Math.round((ms * RATE) / 1000);

function* silence(frames: number): Generator<Uint8Array> {
  for (let left = frames * FRAME_BYTES; left > 0; left -= SILENCE.length) {
    yield SILENCE.subarray(0, Math.min(left, SILENCE.length));
  }
}

function monoToStereo(samples: Float32Array): Float32Array {
  const stereo = new Float32Array(samples.length * CHANNELS);
  samples.forEach((x, n) => stereo.fill(x, n * CHANNELS, (n + 1) * CHANNELS));
  return stereo;
}

/** The whole file, front to back, with one voice asset in memory at a time. */
async function* trackParts(projectDir: string, fit: NarrationFit): AsyncGenerator<Uint8Array> {
  const total = framesAt(fit.durationMs);
  yield floatWavHeader(CHANNELS, RATE, total);
  let written = 0;
  for (const item of fit.items) {
    if (item.kind === 'gap' || item.narration.source === 'estimate' || item.narration.voicePath === null) continue;
    const { voicePath, startMs } = item.narration;
    const read = await readWav(path.resolve(projectDir, voicePath));
    if (!read.ok) throw new Error(read.reason);
    const { samples, frames, channels } = read.wav;
    const start = framesAt(startMs);
    // The header already states the length, so a voice other than the one the fit was made for cannot be written.
    if (start < written || start + frames > total) throw new Error(`${voicePath} does not fit its place in the timeline`);
    yield* silence(start - written);
    const stereo = channels === 1 ? monoToStereo(samples) : samples;
    yield new Uint8Array(stereo.buffer, stereo.byteOffset, stereo.byteLength);
    written = start + frames;
  }
  yield* silence(total - written);
}

/** Writes the track to `file`, an absolute path inside the project, and records nothing. */
export async function writeTrackTo(projectDir: string, fit: NarrationFit, file: string, fs: NarrationFs): Promise<void> {
  try {
    await fs.mkdir(path.dirname(file));
    await writeBinaryAtomic(fs, file, trackParts(projectDir, fit));
  } catch (error) {
    const relative = path.relative(projectDir, file).split(path.sep).join('/');
    const message = error instanceof Error ? error.message : String(error);
    throw new NarrationError('track_write_failed', `${relative} could not be written: ${message}`, error);
  }
}

/** Forgets the voices of narrations `demo.json` no longer has and gives their IDs. Their files stay in `voice/`. */
export async function forgetRemovedVoices({ pm, demo }: NarrationProject): Promise<readonly string[]> {
  const ids = new Set(demo.narration.map((n) => n.id));
  const removed = pm.entries().flatMap(({ kind, key }) =>
    (kind === 'voice-audio' && key !== undefined && !ids.has(key) ? [key] : []));
  for (const key of removed) await pm.forget({ kind: 'voice-audio', key });
  return removed;
}

/**
 * Writes and records the track. Its input is every recorded voice, so the removed ones are forgotten first. A refusal by
 * the project (a stale input) is its own `ProjectError`.
 */
export async function buildNarrationTrack(project: NarrationProject, fit: NarrationFit,
  fs: NarrationFs): Promise<ArtifactEntry> {
  const { pm } = project;
  const relative = expectedPath('narration-track', undefined);
  await writeTrackTo(pm.projectDir, fit, path.join(pm.projectDir, ...relative.split('/')), fs);
  await forgetRemovedVoices(project);
  return pm.record({ kind: 'narration-track', path: relative });
}
