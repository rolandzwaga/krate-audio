// A recursive listing of a tree (plan section 7 "Helpers"): path, size, mtime and SHA-256 of every entry, so a test
// can prove a command wrote nothing. Links (junctions) are listed from lstat and never followed.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';

export interface ListingEntry {
  /** Relative to the listed root, forward slashes. */
  readonly path: string;
  readonly kind: 'dir' | 'file' | 'link';
  readonly size: number;
  readonly mtimeMs: number;
  /** Files only. */
  readonly sha256?: string;
}

export function listTree(root: string): ListingEntry[] {
  const entries: ListingEntry[] = [];
  const walk = (dir: string): void => {
    for (const name of fs.readdirSync(dir)) {
      const full = path.join(dir, name);
      const relative = path.relative(root, full).split(path.sep).join('/');
      const st = fs.lstatSync(full);
      const facts = { path: relative, size: st.size, mtimeMs: st.mtimeMs };
      if (st.isSymbolicLink()) {
        entries.push({ ...facts, kind: 'link' });
      } else if (st.isDirectory()) {
        entries.push({ ...facts, kind: 'dir' });
        walk(full);
      } else {
        const sha256 = createHash('sha256').update(fs.readFileSync(full)).digest('hex');
        entries.push({ ...facts, kind: 'file', sha256 });
      }
    }
  };
  walk(root);
  return entries.sort((a, b) => (a.path < b.path ? -1 : a.path > b.path ? 1 : 0));
}
