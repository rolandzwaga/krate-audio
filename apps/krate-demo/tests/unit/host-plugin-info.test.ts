// SC-018, SC-005 (gate: `getParameterDisplay`); FR-021: the host adapter's two reads the metadata generator needs, the
// loaded plugin's `plugin.load` facts and one `param.get` reading with its display string, against the in-memory fake
// host (specs/krate-demo-phase6/plan.md section 3.18 and section 7.2 row `host-plugin-info.test.ts`; tasks.md T012).
// Neither new type carries a `VstParamId` (Phase 5 SC-031); `host-api-types.test.ts` stays as it is.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, expectTypeOf, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, ParameterDisplay, PluginInfo } from '../../src/host/index.ts';
import type { ParameterIdMap, VstParamId } from '../../src/host/types.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const PARAMETER_MAP: ParameterIdMap = {
  entries: [
    { semanticId: 'output.gain', vstId: 0 as VstParamId },
    { semanticId: 'output.bypass', vstId: 1 as VstParamId },
  ],
};

/** A fixture-shaped dump (fixture_ids.h: kGainId = 0, kBypassId = 1), schema-valid per plugin-listParameters.schema.json. */
const FIXTURE_DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: '', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false, isHidden: false,
    isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.5',
  },
  {
    index: 1, id: 1, title: 'Bypass', shortTitle: 'Bypass', units: '', stepCount: 1, defaultNormalizedValue: 0,
    unitId: 0, flags: 65537, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false, isHidden: false,
    isProgramChange: false, isBypass: true, value: 0, valueString: 'Off', valueStrings: ['Off', 'On'],
  },
];

/** A `plugin.load` result unlike the fake's default in every member the session keeps. */
const CLASS_INFO = {
  name: 'Fixture Gain', vendor: 'Krate Audio Test', version: '1.2.3', sdkVersion: 'VST 3.7.14',
  category: 'Audio Module Class', classId: 'E6E4FE57C136AA06A827A45704697E0B', controllerClassId: 'ABCDEF0123456789ABCDEF0123456789',
};
const PARAMETER_COUNT = 7;
const BUSES = {
  audioInputs: [{ name: 'Stereo In', channels: 2 }],
  audioOutputs: [{ name: 'Stereo Out', channels: 2 }, { name: 'Aux Out', channels: 1 }],
  eventInputs: 0,
};
const LOAD_RESULT = {
  classInfo: CLASS_INFO,
  parameterCount: PARAMETER_COUNT,
  tailSamples: '128',
  latencySamples: 64,
  buses: BUSES,
  setupCalls: [{ call: 'initialize', result: 0, resultName: 'kResultOk', thread: 'ui' }],
};

function makeDir(dir: string): string {
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

describe('host adapter: pluginInfo() and getParameterDisplay() (FR-021)', () => {
  const temp = useTempDir('krate-demo-p6-plugin-info-');
  let close: (() => Promise<unknown>) | undefined;

  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
  });

  afterEach(async () => {
    const end = close;
    close = undefined;
    if (end !== undefined) await end();
    vi.useRealTimers();
  });

  /** Opens a session on a fake host whose `plugin.load` answers `LOAD_RESULT` and whose `param.get` answers `display`. */
  async function openSession(display = { value: 0.25, valueString: '-12.0 dB' }): Promise<{ host: HostAdapter; core: FakeHostCore }> {
    const stubs = stubVst3Roots(temp.path);
    const hostExe = path.join(makeDir(path.join(temp.path, 'bin')), 'krate_demo_host.exe');
    fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');

    const core = new FakeHostCore({ dump: FIXTURE_DUMP });
    const fake = fakeLauncher(() => core);
    core.on('plugin.load', (_params, id) => {
      core.reply(id, LOAD_RESULT);
    });
    core.on('param.get', (params, id) => {
      core.reply(id, { id: (params as { id: number }).id, ...display });
    });
    core.on('host.shutdown', (_params, id) => {
      core.reply(id, { exiting: true });
      setImmediate(() => {
        const child = fake.last();
        child.closeStdout();
        child.exitWith(0, null);
      });
    });

    const host = await openHostSession({
      hostExe,
      modulePath: makeDir(path.join(temp.path, 'build', 'Fixture.vst3')),
      parameterMap: PARAMETER_MAP,
      presetMap: { entries: [] },
      recordDir: makeDir(path.join(temp.path, 'record')),
      workDir: makeDir(path.join(temp.path, 'work')),
      launcher: fake.launcher,
      env: { ...stubs.overrides },
    });
    close = () => host.shutdown();
    return { host, core };
  }

  it('pluginInfo returns the plugin.load result as sent', async () => {
    const { host } = await openSession();
    // FR-008 (specs/krate-demo-phase10): the tail length is kept as sent, a decimal string.
    expect(host.pluginInfo()).toStrictEqual({
      classInfo: CLASS_INFO, parameterCount: PARAMETER_COUNT, buses: BUSES, tailSamples: '128',
    });
  });

  it('getParameterDisplay returns value and valueString', async () => {
    const { host, core } = await openSession();
    const before = core.received.length;
    await expect(host.getParameterDisplay('output.gain')).resolves.toStrictEqual({ value: 0.25, valueString: '-12.0 dB' });
    const sent = core.received.slice(before);
    expect(sent.map((r) => r.method)).toEqual(['param.get']);
    expect(sent[0]?.params).toEqual({ id: 0 });
  });

  it('getParameterDisplay of an unknown ID throws UnknownParameter and sends nothing', async () => {
    const { host, core } = await openSession();
    const before = core.received.length;
    await expect(host.getParameterDisplay('absent')).rejects.toMatchObject({ name_: 'UnknownParameter' });
    // A VST ID spelled as text is not a semantic ID.
    await expect(host.getParameterDisplay('0')).rejects.toMatchObject({ name_: 'UnknownParameter' });
    expect(core.received.slice(before)).toEqual([]);
    expect(core.received.some((r) => r.method === 'param.get')).toBe(false);
  });

  it('neither type has a VstParamId member', () => {
    expectTypeOf<PluginInfo>().toEqualTypeOf<{
      readonly classInfo: {
        readonly name: string;
        readonly vendor: string;
        readonly version: string;
        readonly sdkVersion: string;
        readonly category: string;
        readonly classId: string;
        readonly controllerClassId: string;
      };
      readonly parameterCount: number;
      readonly buses: {
        readonly audioInputs: readonly { readonly name: string; readonly channels: number }[];
        readonly audioOutputs: readonly { readonly name: string; readonly channels: number }[];
        readonly eventInputs: number;
      };
      readonly tailSamples: string;
    }>();
    expectTypeOf<ParameterDisplay>().toEqualTypeOf<{ readonly value: number; readonly valueString: string }>();
    // `VstParamId` is a branded number, so the exact shapes above (plain `number` everywhere) exclude it.
    expectTypeOf<ParameterDisplay['value']>().not.toEqualTypeOf<VstParamId>();
    expectTypeOf<HostAdapter['getParameterDisplay']>().parameter(0).toEqualTypeOf<string>();
    expectTypeOf<HostAdapter['pluginInfo']>().returns.toEqualTypeOf<PluginInfo>();
  });
});
