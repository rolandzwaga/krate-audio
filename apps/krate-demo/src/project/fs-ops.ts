// The injectable file-system seam the manifest writer uses (plan §3.2.5; the SC-009 and SC-027 fault seam).

import * as fsp from 'node:fs/promises';

export interface FsOps {
  writeFile(path: string, data: string): Promise<void>;
  rename(from: string, to: string): Promise<void>;
  rm(path: string): Promise<void>;
}

export const nodeFsOps: FsOps = {
  writeFile: (path, data) => fsp.writeFile(path, data, 'utf8'),
  rename: (from, to) => fsp.rename(from, to),
  rm: (path) => fsp.rm(path, { force: true }),
};
