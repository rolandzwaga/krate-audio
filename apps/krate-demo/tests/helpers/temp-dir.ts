// A per-test temporary directory (plan section 6 "Where files are written"; FR-091 to FR-093): created under the OS
// temp directory and resolved to its real path, removed after each test with every junction it made unlinked first,
// so a recursive delete never follows a link out of the temp root.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { afterEach, beforeEach } from 'vitest';

export interface TreeRemovalOps {
  readonly unlinkSync: (p: string) => void;
  readonly rmSync: (p: string, options: { readonly recursive: true; readonly force: true }) => void;
}

const nodeRemovalOps: TreeRemovalOps = {
  unlinkSync: (p) => {
    fs.unlinkSync(p);
  },
  rmSync: (p, options) => {
    fs.rmSync(p, options);
  },
};

function isMissing(error: unknown): boolean {
  return error instanceof Error && 'code' in error && error.code === 'ENOENT';
}

/** Unlinks each junction (one a test already removed is skipped), then deletes the tree. */
export function removeTempTree(dir: string, junctions: readonly string[], ops: TreeRemovalOps = nodeRemovalOps): void {
  for (const link of junctions) {
    try {
      ops.unlinkSync(link);
    } catch (error) {
      if (!isMissing(error)) throw error;
    }
  }
  ops.rmSync(dir, { recursive: true, force: true });
}

/** True when `p` lies strictly below `root` (path.win32.relative compares without letter case). */
function isStrictlyInside(root: string, p: string): boolean {
  const relative = path.relative(root, p);
  return relative !== '' && relative.split(path.sep)[0] !== '..' && !path.isAbsolute(relative);
}

export interface TempDir {
  /** The current test's directory: a real path under the OS temp directory. */
  readonly path: string;
  /** The junctions made in the current test, unlinked before the directory is deleted. */
  readonly junctions: readonly string[];
  /** Makes a directory junction; both paths must lie inside the temp root, else it throws. */
  readonly junction: (linkPath: string, target: string) => void;
}

export function useTempDir(prefix = 'krate-demo-p4-'): TempDir {
  let current: string | undefined;
  let made: string[] = [];

  beforeEach(() => {
    current = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), prefix)));
    made = [];
  });

  afterEach(() => {
    const dir = current;
    const links = made;
    current = undefined;
    made = [];
    if (dir !== undefined) removeTempTree(dir, links);
  });

  const root = (): string => {
    if (current === undefined) throw new Error('useTempDir: no temp directory outside a test');
    return current;
  };

  return {
    get path() {
      return root();
    },
    get junctions() {
      return [...made];
    },
    junction: (linkPath, target) => {
      const dir = root();
      const link = path.resolve(linkPath);
      const to = path.resolve(target);
      for (const p of [link, to]) {
        if (!isStrictlyInside(dir, p)) throw new Error(`useTempDir: ${p} is outside the temp root ${dir}`);
      }
      fs.symlinkSync(to, link, 'junction');
      made.push(link);
    },
  };
}
