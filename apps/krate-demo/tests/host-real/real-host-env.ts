// The opt-in host cases' environment (specs/krate-demo-phase5/plan.md PD17, section 7.4; tasks.md T005 item 9). These
// files are collected only by vitest.host.config.ts; each calls `requireRealHostEnv` at its top, so a lane that forgot
// a variable fails at collection instead of passing empty.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { afterEach, beforeEach } from 'vitest';

import type { ParameterIdMap, VstParamId } from '../../src/host/types.ts';

/** The named variables' values; throws listing every missing (unset or empty) one. */
export function requireRealHostEnv(names: readonly string[]): Record<string, string> {
  const values: Record<string, string> = {};
  const missing: string[] = [];
  for (const name of names) {
    const value = process.env[name];
    if (value === undefined || value === '') missing.push(name);
    else values[name] = value;
  }
  if (missing.length > 0) {
    throw new Error(`opt-in host cases need the environment variables ${missing.join(', ')} (plan PD17)`);
  }
  return values;
}

/** The fixture plugin's map: `fixture-plugin/src/fixture_ids.h` `kGainId = 0`, `kBypassId = 1`. */
export function fixtureParameterMap(): ParameterIdMap {
  return {
    entries: [
      { semanticId: 'gain', vstId: 0 as VstParamId },
      { semanticId: 'bypass', vstId: 1 as VstParamId },
    ],
  };
}

/** A per-test directory under `os.tmpdir()`, created before each test and removed after it. */
export function useRealHostTempDir(): { readonly path: string } {
  let current: string | undefined;

  beforeEach(() => {
    current = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-host-real-'));
  });

  afterEach(() => {
    if (current !== undefined) fs.rmSync(current, { recursive: true, force: true });
    current = undefined;
  });

  return {
    get path(): string {
      if (current === undefined) throw new Error('useRealHostTempDir: no test is running');
      return current;
    },
  };
}
