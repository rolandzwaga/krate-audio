// The narration's binary WAV writer (specs/krate-demo-phase14/tasks.md T019; plan section 3.10; spec FR-015): the 58-byte
// header of host/src/wav_writer.cpp:3-12, and the temporary-file-and-rename write through `NarrationFs`.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { readWav } from '../../src/capture/wav.ts';
import { floatWavHeader, nodeNarrationFs, writeBinaryAtomic } from '../../src/narration/wav-writer.ts';
import type { NarrationFs } from '../../src/narration/wav-writer.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const RATE = 48_000;

/** Interleaved samples whose values differ between frames and channels. */
function testSamples(channels: 1 | 2, frames: number): Float32Array {
  return Float32Array.from({ length: frames * channels }, (_, i) => Math.sin(i * 0.37) * (i % 2 === 0 ? 0.9 : 0.4));
}

function bytesOf(samples: Float32Array): Uint8Array {
  return new Uint8Array(samples.buffer, samples.byteOffset, samples.byteLength);
}

async function* streamed(parts: readonly Uint8Array[]): AsyncGenerator<Uint8Array> {
  for (const part of parts) {
    await Promise.resolve();
    yield part;
  }
}

/** The real file system with a rename that fails with `code` the first `failures` times. */
function failingRename(code: string, failures: number): { readonly seam: NarrationFs; readonly calls: () => number } {
  let calls = 0;
  const seam: NarrationFs = {
    ...nodeNarrationFs,
    rename: (from, to) => {
      calls += 1;
      return calls <= failures
        ? Promise.reject(Object.assign(new Error(`${code}: simulated`), { code }))
        : nodeNarrationFs.rename(from, to);
    },
  };
  return { seam, calls: () => calls };
}

describe('floatWavHeader', () => {
  it.each([
    { channels: 1, blockAlign: 4 },
    { channels: 2, blockAlign: 8 },
  ] as const)('is the 58-byte float header for $channels channel(s)', ({ channels, blockAlign }) => {
    const frames = 1234;
    const header = Buffer.from(floatWavHeader(channels, RATE, frames));

    expect(header.length).toBe(58);
    expect(header.toString('latin1', 0, 4)).toBe('RIFF');
    expect(header.readUInt32LE(4)).toBe(50 + frames * blockAlign);
    expect(header.toString('latin1', 8, 16)).toBe('WAVEfmt ');
    expect(header.readUInt32LE(16)).toBe(18);
    expect(header.readUInt16LE(20)).toBe(3);
    expect(header.readUInt16LE(22)).toBe(channels);
    expect(header.readUInt32LE(24)).toBe(RATE);
    expect(header.readUInt32LE(28)).toBe(RATE * blockAlign);
    expect(header.readUInt16LE(32)).toBe(blockAlign);
    expect(header.readUInt16LE(34)).toBe(32);
    expect(header.readUInt16LE(36)).toBe(0);
    expect(header.toString('latin1', 38, 42)).toBe('fact');
    expect(header.readUInt32LE(42)).toBe(4);
    expect(header.readUInt32LE(46)).toBe(frames);
    expect(header.toString('latin1', 50, 54)).toBe('data');
    expect(header.readUInt32LE(54)).toBe(frames * blockAlign);
  });
});

describe('writeBinaryAtomic', () => {
  const temp = useTempDir('krate-demo-p14-wav-');

  it.each([1, 2] as const)('a written file of %i channel(s) reads back through readWav', async (channels) => {
    const frames = 480;
    const samples = testSamples(channels, frames);
    const file = path.join(temp.path, 'voice.wav');

    await writeBinaryAtomic(nodeNarrationFs, file, [floatWavHeader(channels, RATE, frames), bytesOf(samples)]);

    const read = await readWav(file);
    if (!read.ok) throw new Error(read.reason);
    expect(read.wav.sampleRate).toBe(RATE);
    expect(read.wav.channels).toBe(channels);
    expect(read.wav.frames).toBe(frames);
    expect(read.wav.samples.length).toBe(samples.length);
    const maxDifference = samples.reduce((max, x, i) => Math.max(max, Math.abs(x - (read.wav.samples[i] ?? NaN))), 0);
    expect(maxDifference).toBe(0);
    expect(fs.readdirSync(temp.path)).toEqual(['voice.wav']);
  });

  it('the array and the async-iterable form give equal bytes', async () => {
    const body = bytesOf(testSamples(2, 300));
    const parts = [floatWavHeader(2, RATE, 300), body.subarray(0, 1001), body.subarray(1001)];
    const fromArray = path.join(temp.path, 'array.wav');
    const fromStream = path.join(temp.path, 'stream.wav');

    await writeBinaryAtomic(nodeNarrationFs, fromArray, parts);
    await writeBinaryAtomic(nodeNarrationFs, fromStream, streamed(parts));

    const expected = Buffer.concat(parts);
    expect(fs.readFileSync(fromArray).equals(expected)).toBe(true);
    expect(fs.readFileSync(fromStream).equals(expected)).toBe(true);
  });

  it('one EPERM on the rename, then success', async () => {
    const file = path.join(temp.path, 'voice.wav');
    fs.writeFileSync(file, 'old');
    const { seam, calls } = failingRename('EPERM', 1);

    await writeBinaryAtomic(seam, file, [Buffer.from('new')]);

    expect(calls()).toBe(2);
    expect(fs.readFileSync(file, 'utf8')).toBe('new');
    expect(fs.readdirSync(temp.path)).toEqual(['voice.wav']);
  });

  it("a lasting EBUSY leaves the old target's bytes and no temporary file", async () => {
    const file = path.join(temp.path, 'voice.wav');
    fs.writeFileSync(file, 'old');
    const { seam, calls } = failingRename('EBUSY', Infinity);

    await expect(writeBinaryAtomic(seam, file, [Buffer.from('new')])).rejects.toThrow('EBUSY');

    expect(calls()).toBeGreaterThan(1);
    expect(fs.readFileSync(file, 'utf8')).toBe('old');
    expect(fs.readdirSync(temp.path)).toEqual(['voice.wav']);
  });

  it('a failing part source removes the temporary file and leaves the old target', async () => {
    const file = path.join(temp.path, 'voice.wav');
    fs.writeFileSync(file, 'old');
    let filesDuringWrite: string[] = [];
    async function* failing(): AsyncGenerator<Uint8Array> {
      yield* streamed([Buffer.from('new')]);
      filesDuringWrite = fs.readdirSync(temp.path);
      throw new Error('the source failed');
    }

    await expect(writeBinaryAtomic(nodeNarrationFs, file, failing())).rejects.toThrow('the source failed');

    expect(filesDuringWrite).toHaveLength(2);
    expect(fs.readFileSync(file, 'utf8')).toBe('old');
    expect(fs.readdirSync(temp.path)).toEqual(['voice.wav']);
  });
});
