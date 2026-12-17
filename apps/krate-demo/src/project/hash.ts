// Streamed file hashing (plan §3.2.3; FR-023, FR-035): the stream is the only data source, one chunk in memory.

import { createHash } from 'node:crypto';
import { createReadStream } from 'node:fs';
import type { Readable } from 'node:stream';

export interface HashOptions {
  readonly chunkBytes?: number; // default 1 MiB; the SC-022 seam
  // The stream source, default (p, hwm) => fs.createReadStream(p, { highWaterMark: hwm }); the SC-022 seam.
  readonly openStream?: (absPath: string, highWaterMark: number) => Readable;
}

const DEFAULT_CHUNK_BYTES = 1024 * 1024;

const openFileStream = (absPath: string, highWaterMark: number): Readable => createReadStream(absPath, { highWaterMark });

/** Hashes the file through the stream; a missing file rejects with the stream's ENOENT (or ENOTDIR) error. */
export async function hashFile(absPath: string, options?: HashOptions): Promise<{ sha256: string; bytes: number }> {
  const chunkBytes = options?.chunkBytes ?? DEFAULT_CHUNK_BYTES;
  const openStream = options?.openStream ?? openFileStream;
  const hash = createHash('sha256');
  let bytes = 0;
  for await (const chunk of openStream(absPath, chunkBytes) as AsyncIterable<unknown>) {
    if (!(chunk instanceof Uint8Array)) throw new TypeError(`hashFile: ${absPath} streamed a non-byte chunk`);
    hash.update(chunk);
    bytes += chunk.byteLength;
  }
  return { sha256: hash.digest('hex'), bytes };
}

/** node:crypto createHash('sha256'), lower-case hex; a string is hashed as its UTF-8 bytes. */
export function sha256Hex(data: string | Uint8Array): string {
  return createHash('sha256').update(data).digest('hex');
}
