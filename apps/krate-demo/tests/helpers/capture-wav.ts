// Synthetic WAV files for the capture tests (specs/krate-demo-phase9/tasks.md T015; plan section 7.2
// `capture-audio.test.ts`). Writes the host's layout (`apps/krate-demo/host/src/wav_writer.cpp:1-10`: RIFF/WAVE,
// `fmt ` 18 bytes with format tag 3 and 32 bits, `fact` with the frame count, `data` of interleaved little-endian
// float32 frames) from one generator per channel, into a path the caller takes from `useTempDir`. Variants: a
// truncated file (the header claims more frames than the data holds) and a PCM16 file (format tag 1).

import * as fs from 'node:fs';

/** One channel's sample at frame `n` of a file at `sampleRate`. */
export type ChannelGenerator = (n: number, sampleRate: number) => number;

/** A sine whose RMS is `dbfsRms` dBFS (amplitude √2 · 10^(dB/20)); whole cycles over the window give the exact RMS. */
export function sine(dbfsRms: number, frequencyHz = 1000): ChannelGenerator {
  const amplitude = Math.SQRT2 * 10 ** (dbfsRms / 20);
  return (n, sampleRate) => amplitude * Math.sin((2 * Math.PI * frequencyHz * n) / sampleRate);
}

export const silence: ChannelGenerator = () => 0;

/** `gen` with the sample at frame `at` replaced by `value` (a peak, or NaN). */
export function withSampleAt(gen: ChannelGenerator, at: number, value: number): ChannelGenerator {
  return (n, sampleRate) => (n === at ? value : gen(n, sampleRate));
}

/** Each piece runs from the previous piece's `until` (0 for the first) to its own `until` (exclusive); the last piece
 *  runs to the end of the file. */
export function piecewise(pieces: readonly { readonly until: number; readonly gen: ChannelGenerator }[]): ChannelGenerator {
  return (n, sampleRate) => {
    for (const piece of pieces) {
      if (n < piece.until) return piece.gen(n, sampleRate);
    }
    const last = pieces.at(-1);
    return last === undefined ? 0 : last.gen(n, sampleRate);
  };
}

export interface FloatWavSpec {
  readonly sampleRate: number;
  readonly frames: number;
  /** One generator per channel. */
  readonly channels: readonly ChannelGenerator[];
}

const FMT_SIZE = 18; // WAVEFORMATEX with cbSize 0, as wav_writer.cpp:29 writes it

function header(formatTag: number, bits: number, channels: number, sampleRate: number, frames: number): Buffer {
  const blockAlign = channels * (bits / 8);
  const dataSize = frames * blockAlign;
  const b = Buffer.alloc(58);
  b.write('RIFF', 0, 'latin1');
  b.writeUInt32LE(58 - 8 + dataSize, 4);
  b.write('WAVE', 8, 'latin1');
  b.write('fmt ', 12, 'latin1');
  b.writeUInt32LE(FMT_SIZE, 16);
  b.writeUInt16LE(formatTag, 20);
  b.writeUInt16LE(channels, 22);
  b.writeUInt32LE(sampleRate, 24);
  b.writeUInt32LE(sampleRate * blockAlign, 28);
  b.writeUInt16LE(blockAlign, 32);
  b.writeUInt16LE(bits, 34);
  b.writeUInt16LE(0, 36);
  b.write('fact', 38, 'latin1');
  b.writeUInt32LE(4, 42);
  b.writeUInt32LE(frames, 46);
  b.write('data', 50, 'latin1');
  b.writeUInt32LE(dataSize, 54);
  return b;
}

function floatBody(spec: FloatWavSpec, frames: number): Buffer {
  const channels = spec.channels.length;
  const body = Buffer.alloc(frames * channels * 4);
  for (let n = 0; n < frames; ++n) {
    spec.channels.forEach((gen, c) => {
      body.writeFloatLE(gen(n, spec.sampleRate), (n * channels + c) * 4);
    });
  }
  return body;
}

/** A complete float32 WAV, every size patched, as a finalized host writes it. */
export function writeFloatWav(file: string, spec: FloatWavSpec): void {
  const head = header(3, 32, spec.channels.length, spec.sampleRate, spec.frames);
  fs.writeFileSync(file, Buffer.concat([head, floatBody(spec, spec.frames)]));
}

/** A truncated float32 WAV: the header claims `spec.frames` frames, the data holds only `presentFrames`. */
export function writeTruncatedFloatWav(file: string, spec: FloatWavSpec, presentFrames: number): void {
  if (presentFrames >= spec.frames) throw new Error('writeTruncatedFloatWav: presentFrames must be below frames');
  const head = header(3, 32, spec.channels.length, spec.sampleRate, spec.frames);
  fs.writeFileSync(file, Buffer.concat([head, floatBody(spec, presentFrames)]));
}

/** A PCM16 WAV (format tag 1, 16 bits) of silence, which the reader must refuse. */
export function writePcm16Wav(file: string, sampleRate: number, channels: number, frames: number): void {
  const head = header(1, 16, channels, sampleRate, frames);
  fs.writeFileSync(file, Buffer.concat([head, Buffer.alloc(frames * channels * 2)]));
}
