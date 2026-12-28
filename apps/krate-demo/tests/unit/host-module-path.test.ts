// SC-002 (TS half): the adapter refuses a module under a system VST3 folder before it spawns anything
// (specs/krate-demo-phase5/spec.md FR-100, SC-002; plan.md section 3.21 `adapter.ts` and section 7.3 row "SC-002 TS";
// tasks.md T039). The seven paths are P1-01's (specs/krate-demo/probes/results.md), laid out as Phase 4's
// tests/unit/module-path.test.ts lays them out: stub system roots under the test's temp directory, handed to the
// adapter through the `env` option, so no real VST3 folder is ever named and nothing is ever started.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { openHostSession } from '../../src/host/index.ts';
import type { HostSessionOptions, ParameterIdMap } from '../../src/host/index.ts';
import type { VstParamId } from '../../src/host/types.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const PARAMETER_MAP: ParameterIdMap = {
  entries: [
    { semanticId: 'gain', vstId: 0 as VstParamId },
    { semanticId: 'bypass', vstId: 1 as VstParamId },
  ],
};

function makeDir(dir: string): string {
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

describe('SC-002 TS: openHostSession refuses a system VST3 folder before any spawn', () => {
  const temp = useTempDir('krate-demo-p5-');

  it('the seven P1-01 paths each reject E_MODULE_SYSTEM_FOLDER and the launcher is called 0 times', async () => {
    const stubs = stubVst3Roots(temp.path);
    // A plain object, never process.env (Phase 4's convention, module-path.test.ts:2): only the stub roots.
    const env: NodeJS.ProcessEnv = { ...stubs.overrides };
    const stub = {
      local: makeDir(path.join(stubs.roots.local, 'Stub.vst3')),
      common: makeDir(path.join(stubs.roots.common, 'Stub.vst3')),
      common86: makeDir(path.join(stubs.roots.common86, 'Stub.vst3')),
    };
    const base = path.join(temp.path, 'vst3-stubs');
    makeDir(path.join(base, 'elsewhere'));
    const junction = path.join(base, 'junction-to-vst3');
    temp.junction(junction, stubs.roots.common);

    const hostExe = path.join(makeDir(path.join(temp.path, 'bin')), 'krate_demo_host.exe');
    fs.writeFileSync(hostExe, 'not a real host: the launcher is a fake and must never be called\n');

    const cases = [
      { name: 'root-localappdata', module: stub.local },
      { name: 'root-commonprogramfiles', module: stub.common },
      { name: 'root-commonprogramfiles-x86', module: stub.common86 },
      { name: 'upper-case', module: stub.common.toUpperCase() },
      { name: 'forward-slashes', module: stub.local.split('\\').join('/') },
      // Built as text so nothing collapses the `..` before the check resolves it.
      { name: 'dot-dot', module: `${base}\\elsewhere\\..\\commonprogramfiles-x86\\VST3\\Stub.vst3` },
      { name: 'junction', module: path.join(junction, 'Stub.vst3') },
    ];
    expect(cases).toHaveLength(7);

    for (const c of cases) {
      let made = 0;
      const fake = fakeLauncher(() => {
        made += 1;
        return new FakeHostCore();
      });
      const options: HostSessionOptions = {
        hostExe,
        modulePath: c.module,
        parameterMap: PARAMETER_MAP,
        presetMap: { entries: [] },
        recordDir: makeDir(path.join(temp.path, 'record', c.name)),
        workDir: makeDir(path.join(temp.path, 'work', c.name)),
        launcher: fake.launcher,
        env,
      };
      await expect(openHostSession(options), c.name).rejects.toMatchObject({ code: 'E_MODULE_SYSTEM_FOLDER' });
      expect(fake.spawns.length, c.name).toBe(0);
      expect(made, c.name).toBe(0);
    }
  });
});
