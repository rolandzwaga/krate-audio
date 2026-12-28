// SC-022, the streamed hash (specs/krate-demo-phase4/spec.md FR-023, FR-035; plan §3.2.3 and §7 row SC-022).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { Readable } from 'node:stream';
import { describe, expect, it } from 'vitest';

import { hashFile, sha256Hex } from '../../src/project/hash.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

describe('SC-022 streamed hash', () => {
  const temp = useTempDir();

  it('reads 3 x 64 + 1 bytes in four chunks of the real stream and digests them', async () => {
    const bytes = Buffer.alloc(3 * 64 + 1);
    for (let i = 0; i < bytes.length; i++) bytes[i] = (i * 7 + 3) % 256;
    const file = path.join(temp.path, 'data.bin');
    fs.writeFileSync(file, bytes);

    const lengths: number[] = [];
    let completed = false;
    const openStream = (p: string, hwm: number): Readable => {
      expect(hwm).toBe(64);
      const real = fs.createReadStream(p, { highWaterMark: hwm });
      async function* gen(): AsyncGenerator<Buffer> {
        for await (const chunk of real as AsyncIterable<Buffer>) {
          lengths.push(chunk.length);
          yield chunk;
        }
        completed = true;
      }
      return Readable.from(gen());
    };

    const result = await hashFile(file, { chunkBytes: 64, openStream });

    expect(lengths).toEqual([64, 64, 64, 1]);
    expect(completed).toBe(true);
    expect(result.sha256).toBe(createHash('sha256').update(bytes).digest('hex'));
    expect(result.bytes).toBe(193);
  });

  it('a missing file rejects with ENOENT', async () => {
    await expect(hashFile(path.join(temp.path, 'never-written.bin'))).rejects.toMatchObject({ code: 'ENOENT' });
  });

  it('the default stream hashes a file whole', async () => {
    const bytes = Buffer.from('a small file\n', 'utf8');
    const file = path.join(temp.path, 'small.txt');
    fs.writeFileSync(file, bytes);
    const result = await hashFile(file);
    expect(result).toEqual({ sha256: createHash('sha256').update(bytes).digest('hex'), bytes: bytes.length });
  });

  it('hash.ts never reads a whole file', () => {
    const source = fs.readFileSync(new URL('../../src/project/hash.ts', import.meta.url), 'utf8');
    expect(source).not.toContain('readFile');
  });
});

describe('sha256Hex', () => {
  it('is node:crypto SHA-256 in lower-case hex, of strings as UTF-8 and of bytes', () => {
    const text = 'abc é';
    const expected = createHash('sha256').update(Buffer.from(text, 'utf8')).digest('hex');
    expect(sha256Hex(text)).toBe(expected);
    expect(sha256Hex(new Uint8Array(Buffer.from(text, 'utf8')))).toBe(expected);
    expect(sha256Hex(text)).toMatch(/^[0-9a-f]{64}$/);
  });
});
