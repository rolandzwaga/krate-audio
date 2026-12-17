// Stub system VST3 roots under a test's temp directory (plan section 6 "Settings"; FR-093). The four variables are
// the ones apps/krate-demo/probes/driver/run-headless.mjs:426-430 sets: CommonProgramW6432 carries the same stub as
// CommonProgramFiles because Windows sets a 64-bit child's CommonProgramFiles from it at process start. No real
// folder is ever named here.

import * as fs from 'node:fs';
import * as path from 'node:path';

export interface Vst3Stubs {
  readonly overrides: {
    readonly LOCALAPPDATA: string;
    readonly CommonProgramFiles: string;
    readonly CommonProgramW6432: string;
    readonly 'CommonProgramFiles(x86)': string;
  };
  /** The three VST3 directories the overrides make the system roots. */
  readonly roots: { readonly local: string; readonly common: string; readonly common86: string };
}

export function stubVst3Roots(root: string): Vst3Stubs {
  const base = path.join(root, 'vst3-stubs');
  const localAppData = path.join(base, 'localappdata');
  const common = path.join(base, 'commonprogramfiles');
  const common86 = path.join(base, 'commonprogramfiles-x86');
  const roots = {
    local: path.join(localAppData, 'Programs', 'Common', 'VST3'),
    common: path.join(common, 'VST3'),
    common86: path.join(common86, 'VST3'),
  };
  for (const dir of [roots.local, roots.common, roots.common86]) fs.mkdirSync(dir, { recursive: true });
  return {
    overrides: {
      LOCALAPPDATA: localAppData,
      CommonProgramFiles: common,
      CommonProgramW6432: common,
      'CommonProgramFiles(x86)': common86,
    },
    roots,
  };
}
