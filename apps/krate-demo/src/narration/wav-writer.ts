// The binary writer of the voice assets and the narration track, and the file-system seam of this directory
// (specs/krate-demo-phase14/plan.md section 3.10; spec FR-015).

import { randomBytes } from 'node:crypto';
import * as fsp from 'node:fs/promises';

import { renameWithRetry } from '../project/manifest.ts';

/** The fault seam of SC-001, SC-005 and SC-013. It satisfies `FsOps` (src/project/fs-ops.ts). */
export interface NarrationFs {
  /** Creates or replaces the file; text is written as UTF-8. */
  writeFile(path: string, data: string | Uint8Array): Promise<void>;
  append(path: string, data: Uint8Array): Promise<void>;
  rename(from: string, to: string): Promise<void>;
  /** Recursive. */
  mkdir(path: string): Promise<void>;
  /** A file only; a missing one is no error. */
  rm(path: string): Promise<void>;
}

export const nodeNarrationFs: NarrationFs = {
  writeFile: (path, data) => fsp.writeFile(path, data),
  append: (path, data) => fsp.appendFile(path, data),
  rename: (from, to) => fsp.rename(from, to),
  mkdir: async (path) => {
    await fsp.mkdir(path, { recursive: true });
  },
  rm: (path) => fsp.rm(path, { force: true }),
};

const HEADER_BYTES = 58;
const FMT_BYTES = 18; // WAVEFORMATEX with cbSize 0, the non-PCM form
const WAVE_FORMAT_IEEE_FLOAT = 3;
const BYTES_PER_SAMPLE = 4;

/** 58 bytes: RIFF, an 18-byte `fmt ` with tag 3, `fact`, `data` (the layout of host/src/wav_writer.cpp:3-12). */
export function floatWavHeader(channels: 1 | 2, sampleRate: number, frames: number): Uint8Array {
  const blockAlign = channels * BYTES_PER_SAMPLE;
  const dataBytes = frames * blockAlign;
  const header = Buffer.alloc(HEADER_BYTES);
  header.write('RIFF', 0, 'latin1');
  header.writeUInt32LE(HEADER_BYTES - 8 + dataBytes, 4);
  header.write('WAVEfmt ', 8, 'latin1');
  header.writeUInt32LE(FMT_BYTES, 16);
  header.writeUInt16LE(WAVE_FORMAT_IEEE_FLOAT, 20);
  header.writeUInt16LE(channels, 22);
  header.writeUInt32LE(sampleRate, 24);
  header.writeUInt32LE(sampleRate * blockAlign, 28);
  header.writeUInt16LE(blockAlign, 32);
  header.writeUInt16LE(BYTES_PER_SAMPLE * 8, 34);
  header.writeUInt16LE(0, 36); // cbSize
  header.write('fact', 38, 'latin1');
  header.writeUInt32LE(4, 42);
  header.writeUInt32LE(frames, 46);
  header.write('data', 50, 'latin1');
  header.writeUInt32LE(dataBytes, 54);
  return header;
}

/**
 * Writes `<target>.<pid>.<8 hex>.tmp` part by part and renames it over `target` (the retry of `renameWithRetry`). Any
 * failure removes the temporary file, leaves `target` untouched and rejects with the cause as it was thrown; the caller
 * names it (`voice_write_failed`, `track_write_failed`).
 */
export async function writeBinaryAtomic(fs: NarrationFs, target: string,
  parts: AsyncIterable<Uint8Array> | readonly Uint8Array[]): Promise<void> {
  const tmp = `${target}.${String(process.pid)}.${randomBytes(4).toString('hex')}.tmp`;
  try {
    await fs.writeFile(tmp, new Uint8Array(0));
    for await (const part of parts) await fs.append(tmp, part);
    await renameWithRetry(fs, tmp, target);
  } catch (error) {
    await fs.rm(tmp);
    throw error;
  }
}
