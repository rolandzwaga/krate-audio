// The bundle hash (specs/krate-demo-phase6/plan.md section 3.9; DS4): a file's SHA-256, or the ordinal-sorted manifest
// hash of a bundle directory with every link inside it refused.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';

import { isInside } from '../project/paths.ts';
import { MetadataError } from './errors.ts';

const CHUNK_BYTES = 1024 * 1024;

/** Streams the file through SHA-256 one chunk at a time (the synchronous form of src/project/hash.ts `hashFile`). */
function hashFileSync(absPath: string): { sha256: string; bytes: number } {
  const hash = createHash('sha256');
  const chunk = Buffer.allocUnsafe(CHUNK_BYTES);
  let bytes = 0;
  const fd = fs.openSync(absPath, 'r');
  try {
    for (;;) {
      const read = fs.readSync(fd, chunk, 0, CHUNK_BYTES, null);
      if (read === 0) break;
      hash.update(chunk.subarray(0, read));
      bytes += read;
    }
  } finally {
    fs.closeSync(fd);
  }
  return { sha256: hash.digest('hex'), bytes };
}

interface ListingLine {
  readonly key: Buffer;
  readonly line: string;
}

/**
 * DS4: for a `.vst3` that is a single file, the SHA-256 of that file; for a `.vst3` directory, the SHA-256 of one line
 * per regular file below it, `<path relative to the bundle, '/' separators>\t<byte count>\t<SHA-256 hex>\n`, sorted
 * by path in ordinal UTF-8 order. A symbolic link or junction inside the bundle throws `bundle_link_refused`; whatever
 * lies above the bundle (a junction, a drive-letter case, an 8.3 short form) is resolved, not refused.
 */
export function bundleSha256(bundlePath: string): string {
  if (fs.statSync(bundlePath).isFile()) return hashFileSync(bundlePath).sha256;

  const rootReal = fs.realpathSync.native(bundlePath);
  const lines: ListingLine[] = [];

  const walk = (dir: string, relParts: readonly string[]): void => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const p = path.join(dir, entry.name);
      // Node reports a Windows junction as a symbolic link; the containment check catches any other redirection.
      if (fs.lstatSync(p).isSymbolicLink() || !isInside(rootReal, fs.realpathSync.native(p))) {
        throw new MetadataError(
          'bundle_link_refused',
          `bundle ${bundlePath}: ${p} is a symbolic link or junction; a link inside the bundle is refused (DS4)`,
          { bundle: bundlePath, path: p },
        );
      }
      const parts = [...relParts, entry.name];
      if (entry.isDirectory()) {
        walk(p, parts);
      } else if (entry.isFile()) {
        const rel = parts.join('/');
        const { sha256, bytes } = hashFileSync(p);
        lines.push({ key: Buffer.from(rel, 'utf8'), line: `${rel}\t${String(bytes)}\t${sha256}\n` });
      }
    }
  };
  walk(bundlePath, []);

  lines.sort((a, b) => Buffer.compare(a.key, b.key));
  const listing = createHash('sha256');
  for (const { line } of lines) listing.update(line, 'utf8');
  return listing.digest('hex');
}
