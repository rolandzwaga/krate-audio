// DS3, FR-027, FR-028, SC-005 (gate): the sampling session's display tables and its baseline-restore rule, through a
// fake-host session (specs/krate-demo-phase6/plan.md section 3.12 and section 7.2 row `metadata-display.test.ts`;
// tasks.md T025). The fake plays a small plugin: `param.set` stores the value, `param.get` answers the plugin's display
// string for the value it holds, `plugin.listParameters` reports the held values and `state.apply` restores them the
// way each case scripts (exactly, rounded to float32, or off by 1e-3).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, ParameterDumpEntry } from '../../src/host/index.ts';
import type { ParameterIdMap, VstParamId } from '../../src/host/types.ts';
import { TABLE_POINTS, sampleDisplayTables } from '../../src/metadata/display.ts';
import { MetadataError } from '../../src/metadata/errors.ts';
import { joinParameters } from '../../src/metadata/join.ts';
import type { JoinedParameter } from '../../src/metadata/join.ts';
import type { Sidecar } from '../../src/metadata/types.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { dumpEntry, fixtureSidecar } from '../helpers/metadata-fixtures.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const GAIN = 0;
const CUTOFF = 1;
const METER = 2;

/** Loaded values chosen so float32 rounding moves them (`Math.fround(0.3) !== 0.3`). */
const D0_VALUES: ReadonlyMap<number, number> = new Map([[GAIN, 0.3], [CUTOFF, 0.7], [METER, 0.1]]);

const PARAMETER_MAP: ParameterIdMap = {
  entries: [
    { semanticId: 'output.gain', vstId: GAIN as VstParamId },
    { semanticId: 'filter.cutoff', vstId: CUTOFF as VstParamId },
    { semanticId: 'output.meter', vstId: METER as VstParamId },
  ],
};

/** The plugin's own display strings, per parameter and held value. */
function display(id: number, value: number): string {
  if (id === GAIN) return `${(-60 + 60 * value).toFixed(1)} dB`;
  if (id === CUTOFF) return `${String(Math.round(20 * 1000 ** value))} Hz`;
  return `${(value * 100).toFixed(0)} %`;
}

function dump(values: ReadonlyMap<number, number>): ParameterDumpEntry[] {
  const at = (id: number): number => values.get(id) ?? 0;
  return [
    dumpEntry({ id: GAIN, title: 'Gain', units: 'dB', defaultNormalizedValue: 0.5, value: at(GAIN), valueString: display(GAIN, at(GAIN)) }),
    dumpEntry({ id: CUTOFF, title: 'Cutoff', units: 'Hz', defaultNormalizedValue: 0.25, value: at(CUTOFF), valueString: display(CUTOFF, at(CUTOFF)) }),
    dumpEntry({
      id: METER, title: 'Meter', units: '%', defaultNormalizedValue: 0, value: at(METER), valueString: display(METER, at(METER)),
      isReadOnly: true, canAutomate: false, flags: 0,
    }),
  ];
}

const D0 = dump(D0_VALUES);

function sidecar(): Sidecar {
  return {
    ...fixtureSidecar(),
    parameters: [
      { id: 'output.gain', vstId: GAIN, title: 'Gain', description: 'The output level.' },
      { id: 'filter.cutoff', vstId: CUTOFF, title: 'Cutoff', description: 'The filter cutoff.' },
      { id: 'output.meter', vstId: METER, title: 'Meter', description: 'The output meter.' },
    ],
    pages: [],
    features: [],
  };
}

function joined(): readonly JoinedParameter[] {
  return joinParameters(sidecar(), D0).parameters;
}

/** The parameters the generator passes: those that need a table (FR-027). */
function tableParameters(): readonly JoinedParameter[] {
  return joined().filter((p) => p.needs === 'table');
}

const RESTART = { flags: 1 << 2, named: ['kParamValuesChanged'], unhandled: [] };

/** How the fake plugin reacts; `values` is the value it holds per VST ID. */
interface Script {
  /** Called after a `param.set` stored its value, before the reply. */
  onSet?: (id: number, value: number, values: Map<number, number>, core: FakeHostCore) => void;
  /** Called on `state.apply`, before the reply; the default restores the D0 values exactly. */
  onApply?: (values: Map<number, number>, core: FakeHostCore) => void;
}

function makeDir(dir: string): string {
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

function count(core: FakeHostCore, method: string): number {
  return core.received.filter((r) => r.method === method).length;
}

function sets(received: FakeHostCore['received']): { id: number; value: number }[] {
  return received.filter((r) => r.method === 'param.set').map((r) => r.params as { id: number; value: number });
}

function expectedTable(id: number, defaultValue: number): unknown {
  return {
    kind: 'table',
    default: display(id, defaultValue),
    points: TABLE_POINTS.map((v) => ({ normalizedValue: v, display: display(id, v) })),
  };
}

describe('display sampling (FR-027, FR-028)', () => {
  const temp = useTempDir('krate-demo-p6-display-');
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

  async function openSession(script: Script = {}): Promise<{ host: HostAdapter; core: FakeHostCore }> {
    const stubs = stubVst3Roots(temp.path);
    const hostExe = path.join(makeDir(path.join(temp.path, 'bin')), 'krate_demo_host.exe');
    fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');

    const values = new Map(D0_VALUES);
    const core = new FakeHostCore({ dump: D0 });
    const fake = fakeLauncher(() => core);
    core.on('param.set', (params) => {
      const { id, value } = params as { id: number; value: number };
      values.set(id, value);
      script.onSet?.(id, value, values, core);
      return 'auto';
    });
    core.on('param.get', (params, id) => {
      const vstId = (params as { id: number }).id;
      const value = values.get(vstId) ?? 0;
      core.reply(id, { id: vstId, value, valueString: display(vstId, value) });
    });
    core.on('plugin.listParameters', (_params, id) => {
      core.reply(id, { parameters: dump(values) });
    });
    core.on('state.apply', () => {
      if (script.onApply === undefined) {
        for (const [vstId, value] of D0_VALUES) values.set(vstId, value);
      } else {
        script.onApply(values, core);
      }
      return 'auto';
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

  /** A restart on every set of Gain's points that also moves Cutoff, as P1-12's 1001 moves others. */
  const restartOnGain: Script['onSet'] = (id, _value, values, core) => {
    if (id !== GAIN) return;
    values.set(CUTOFF, 0.95);
    core.notify('plugin.restart', RESTART);
  };

  it('table equals the scripted display strings', async () => {
    const { host, core } = await openSession();
    const before = core.received.length;
    const result = await sampleDisplayTables(host, tableParameters(), D0);

    expect(result.resets).toBe(0);
    expect([...result.tables.keys()]).toEqual([GAIN, CUTOFF]);
    expect(result.tables.get(GAIN)).toStrictEqual(expectedTable(GAIN, 0.5));
    expect(result.tables.get(CUTOFF)).toStrictEqual(expectedTable(CUTOFF, 0.25));

    // VST-ID order: eleven points and the default, then the value the parameter had before its points.
    const sent = sets(core.received.slice(before));
    expect(sent).toEqual([
      ...TABLE_POINTS.map((value) => ({ id: GAIN, value })), { id: GAIN, value: 0.5 }, { id: GAIN, value: 0.3 },
      ...TABLE_POINTS.map((value) => ({ id: CUTOFF, value })), { id: CUTOFF, value: 0.25 }, { id: CUTOFF, value: 0.7 },
    ]);
    expect(count(core, 'state.apply')).toBe(0);
  });

  it("a plugin.restart during a parameter's points causes exactly one reset", async () => {
    const { host, core } = await openSession({ onSet: restartOnGain });
    const result = await sampleDisplayTables(host, tableParameters(), D0);

    expect(result.resets).toBe(1);
    expect(count(core, 'state.apply')).toBe(1);
    // The reset replaces Gain's set back; Cutoff, read after the reset, is set back to its value.
    const sent = sets(core.received);
    expect(sent.filter((s) => s.id === GAIN)).toEqual([
      ...TABLE_POINTS.map((value) => ({ id: GAIN, value })), { id: GAIN, value: 0.5 },
    ]);
    expect(sent.at(-1)).toEqual({ id: CUTOFF, value: 0.7 });
    // D1 is taken right after the reset, before any further set.
    const methods = core.received.map((r) => r.method);
    const applied = methods.indexOf('state.apply');
    expect(methods.slice(applied + 1).find((m) => m === 'plugin.listParameters' || m === 'param.set')).toBe('plugin.listParameters');
    expect(result.tables.get(CUTOFF)).toStrictEqual(expectedTable(CUTOFF, 0.25));
  });

  it('a plugin.restart sent during the reset itself causes none', async () => {
    const { host, core } = await openSession({
      onSet: restartOnGain,
      onApply: (values, c) => {
        for (const [vstId, value] of D0_VALUES) values.set(vstId, value);
        c.notify('plugin.restart', RESTART);
      },
    });
    const result = await sampleDisplayTables(host, tableParameters(), D0);

    expect(result.resets).toBe(1);
    expect(count(core, 'state.apply')).toBe(1);
    expect(sets(core.received).at(-1)).toEqual({ id: CUTOFF, value: 0.7 });
  });

  it('fround restore passes (D1 within 1e-6, final within 1e-9 of D1)', async () => {
    // Non-vacuous: the restored values differ from D0, by less than 1e-6.
    for (const value of D0_VALUES.values()) {
      expect(Math.fround(value)).not.toBe(value);
      expect(Math.abs(Math.fround(value) - value)).toBeLessThan(1e-6);
    }
    const { host, core } = await openSession({
      onSet: restartOnGain,
      onApply: (values) => {
        for (const [vstId, value] of D0_VALUES) values.set(vstId, Math.fround(value));
      },
    });
    const result = await sampleDisplayTables(host, tableParameters(), D0);

    expect(result.resets).toBe(1);
    // Cutoff is set back to its D1 value, not its D0 value.
    expect(sets(core.received).at(-1)).toEqual({ id: CUTOFF, value: Math.fround(0.7) });
  });

  it('restore off by 1e-3 fails baseline_not_restored naming the parameter and D0', async () => {
    const { host } = await openSession({
      onSet: restartOnGain,
      onApply: (values) => {
        for (const [vstId, value] of D0_VALUES) values.set(vstId, value);
        values.set(CUTOFF, 0.7 + 1e-3);
      },
    });
    const run = sampleDisplayTables(host, tableParameters(), D0);

    await expect(run).rejects.toBeInstanceOf(MetadataError);
    await expect(run).rejects.toMatchObject({
      name_: 'baseline_not_restored',
      data: { against: 'D0', parameters: [{ vstId: CUTOFF, title: 'Cutoff', expected: 0.7, found: 0.7 + 1e-3 }] },
    });
    await expect(run).rejects.toThrow(/D0/);
    await expect(run).rejects.toThrow(/Cutoff/);
  });

  it('final dump differing fails baseline_not_restored', async () => {
    // A set of Cutoff silently moves Gain, which was read before and is not set again; no event, so no reset.
    const { host, core } = await openSession({
      onSet: (id, _value, values) => {
        if (id === CUTOFF) values.set(GAIN, 0.8);
      },
    });
    const run = sampleDisplayTables(host, tableParameters(), D0);

    await expect(run).rejects.toMatchObject({
      name_: 'baseline_not_restored',
      data: { against: 'D0', parameters: [{ vstId: GAIN, title: 'Gain', expected: 0.3, found: 0.8 }] },
    });
    await expect(run).rejects.toThrow(/Gain/);
    expect(count(core, 'state.apply')).toBe(0);
  });

  it('a final dump differing from D1 after a reset fails baseline_not_restored against D1', async () => {
    const { host } = await openSession({
      onSet: (id, value, values, core) => {
        restartOnGain(id, value, values, core);
        if (id === CUTOFF) values.set(METER, 0.6);
      },
    });
    const run = sampleDisplayTables(host, tableParameters(), D0);

    await expect(run).rejects.toMatchObject({
      name_: 'baseline_not_restored',
      data: { against: 'D1', parameters: [{ vstId: METER, title: 'Meter', expected: 0.1, found: 0.6 }] },
    });
  });

  it('read-only gets {kind: current}, no param.set sent', async () => {
    const all = joined();
    expect(all.find((p) => p.vstId === METER)?.needs).toBe('current');
    const { host, core } = await openSession();
    const result = await sampleDisplayTables(host, tableParameters(), D0);

    expect(result.tables.has(METER)).toBe(false);
    const sentIds = new Set(sets(core.received).map((s) => s.id));
    expect(sentIds).toEqual(new Set([GAIN, CUTOFF]));
    expect(core.received.some((r) => r.method === 'param.set' && (r.params as { id: number }).id === METER)).toBe(false);
  });
});
