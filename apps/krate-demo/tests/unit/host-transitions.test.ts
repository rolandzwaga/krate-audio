// SC-005 (TS), SC-006 (TS), SC-007 (TS), SC-048: transitions to `param` entries in samples and the current-value cache
// (specs/krate-demo-phase5/spec.md FR-103, FR-104, FR-146; plan.md PD7 and section 3.21 `transitions.ts`; plan section
// 7.3 row "SC-005, 006, 007, 048 TS"; tasks.md T034). Green from T060.
//
// The cache drops every parameter on the `preset.load`, `state.apply` and `state.reset` REPLIES (FR-146). Replies are
// not `HostEvent`s (types.ts: notifications only), so the adapter drops on them with `dropAll()`; this file models each
// reply as that call and drives `plugin.restart` / `plugin.edit` through `onHostEvent`.

import { describe, expect, it } from 'vitest';

import { HostAdapterError } from '../../src/host/errors.ts';
import type { WireParamEntry } from '../../src/host/protocol.ts';
import {
  CurrentValueCache,
  expandTransitions,
  msToSamples,
  rampPointStep,
  rampPoints,
  type ExpandContext,
  type TransitionForm,
} from '../../src/host/transitions.ts';
import type { HostEvent, ParameterIdMap, VstParamId } from '../../src/host/types.ts';

// VST3 RestartFlags (extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:134 and :141).
const K_PARAM_VALUES_CHANGED = 1 << 2;
const K_LATENCY_CHANGED = 1 << 3;

const PARAMS: Readonly<Record<string, { vstId: VstParamId; canAutomate: boolean }>> = {
  gain: { vstId: 0 as VstParamId, canAutomate: true },
  cutoff: { vstId: 2 as VstParamId, canAutomate: true },
  drive: { vstId: 4 as VstParamId, canAutomate: true },
  mode: { vstId: 3 as VstParamId, canAutomate: false },
};

const PARAMETER_MAP: ParameterIdMap = {
  entries: Object.entries(PARAMS).map(([semanticId, p]) => ({ semanticId, vstId: p.vstId })),
};

const AUTOMATABLE = ['gain', 'cutoff', 'drive'] as const;

function at<T>(xs: readonly T[], i: number): T {
  const x = xs[i];
  if (x === undefined) throw new Error(`index ${String(i)} out of range (length ${String(xs.length)})`);
  return x;
}

function first<T>(xs: readonly T[]): T {
  return at(xs, 0);
}

function last<T>(xs: readonly T[]): T {
  return at(xs, xs.length - 1);
}

/** A context whose `current()` counts every read that the cache (when given) does not answer: one `param.get` each. */
function makeContext(options: {
  readonly sampleRate?: number;
  readonly blockSize?: number;
  readonly firstTransition?: number;
  readonly cache?: CurrentValueCache;
  readonly hostValues?: Readonly<Record<string, number>>;
}): { readonly ctx: ExpandContext; readonly reads: Map<string, number>; readonly calls: () => number } {
  const reads = new Map<string, number>();
  let calls = 0;
  const ctx: ExpandContext = {
    sampleRate: options.sampleRate ?? 48000,
    blockSize: options.blockSize ?? 256,
    firstTransition: options.firstTransition ?? 0,
    resolve(semanticId: string) {
      const p = PARAMS[semanticId];
      if (p === undefined) throw new Error(`unknown parameter ${semanticId}`);
      return { vstId: p.vstId, canAutomate: p.canAutomate };
    },
    current(semanticId: string) {
      calls++;
      const cached = options.cache?.get(semanticId);
      if (cached !== undefined) return Promise.resolve(cached);
      reads.set(semanticId, (reads.get(semanticId) ?? 0) + 1);
      return Promise.resolve(options.hostValues?.[semanticId] ?? 0.5);
    },
  };
  return { ctx, reads, calls: () => calls };
}

function sampleOf(e: WireParamEntry): number {
  return Number(e.sample);
}

function entriesOf(entries: readonly WireParamEntry[], semanticId: string): WireParamEntry[] {
  const p = PARAMS[semanticId];
  if (p === undefined) throw new Error(`unknown parameter ${semanticId}`);
  return entries.filter((e) => e.id === p.vstId);
}

/** Number of monotonic runs in a value sequence (equal neighbours ignored) and the direction of the first run. */
function monotonicRuns(values: readonly number[]): { readonly runs: number; readonly firstDirection: number } {
  const directions: number[] = [];
  for (let i = 1; i < values.length; i++) {
    const d = Math.sign(at(values, i) - at(values, i - 1));
    if (d !== 0 && (directions.length === 0 || last(directions) !== d)) directions.push(d);
  }
  return { runs: directions.length, firstDirection: directions[0] ?? 0 };
}

function restart(flags: number, named: readonly string[]): HostEvent {
  return { method: 'plugin.restart', params: { flags, named, unhandled: [] } };
}

function pluginEdit(vstId: VstParamId, value: number): HostEvent {
  return { method: 'plugin.edit', params: { phase: 'perform', id: vstId, value, thread: 'ui', origin: 'plugin' } };
}

describe('msToSamples (DS10)', () => {
  it('rounds once to the nearest sample and refuses a negative time', () => {
    expect(msToSamples(0, 48000)).toBe(0);
    expect(msToSamples(1000, 48000)).toBe(48000);
    expect(msToSamples(333, 44100)).toBe(14685);
    expect(msToSamples(250, 48000)).toBe(12000);
    expect(() => msToSamples(-1, 48000)).toThrow();
  });
});

describe('PD7 ramp point step', () => {
  it('is min(blockSize, max(64, ceil(blockSize / 16))): 32, 64, 256 at blocks 32, 256, 4096', () => {
    expect(rampPointStep(32)).toBe(32);
    expect(rampPointStep(256)).toBe(64);
    expect(rampPointStep(4096)).toBe(256);
  });
});

describe('SC-006 ramps (rampPoints)', () => {
  const lengths = [0, 1, 255, 256, 257, 48000] as const;
  const blockSizes = [
    { blockSize: 32, step: 32 },
    { blockSize: 256, step: 64 },
    { blockSize: 4096, step: 256 },
  ] as const;
  const directions = [
    { name: 'up', from: 0.1, to: 0.9 },
    { name: 'down', from: 0.9, to: 0.1 },
  ] as const;
  const starts = [0, 1000] as const;

  for (const { blockSize, step } of blockSizes) {
    for (const length of lengths) {
      for (const { name, from, to } of directions) {
        for (const start of starts) {
          it(`L ${String(length)}, block ${String(blockSize)}, ${name}, start ${String(start)}`, () => {
            const points = rampPoints(start, from, to, length, blockSize);
            expect(points.length).toBeGreaterThan(0);

            // First point at the start sample, last at exactly start + L with exactly the target.
            expect(first(points).sample).toBe(start);
            expect(last(points).sample).toBe(start + length);
            expect(last(points).value).toBe(to);
            if (length > 0) expect(first(points).value).toBe(from);
            else expect(points.length).toBe(1);

            // PD7 grid: start, start + s, start + 2s, ..., then the end point (gap in (0, s]).
            if (length > 0) expect(points.length).toBe(Math.ceil(length / step) + 1);
            for (let i = 1; i < points.length; i++) {
              const gap = at(points, i).sample - at(points, i - 1).sample;
              if (i < points.length - 1) expect(gap).toBe(step);
              else {
                expect(gap).toBeGreaterThan(0);
                expect(gap).toBeLessThanOrEqual(step);
              }
            }

            // Monotonic in the ramp's direction, and linear in the normalized value.
            const sign = Math.sign(to - from);
            for (let i = 1; i < points.length; i++) {
              expect(Math.sign(at(points, i).value - at(points, i - 1).value) * sign).toBeGreaterThanOrEqual(0);
            }
            if (length > 0) {
              for (const p of points) {
                const expected = from + ((to - from) * (p.sample - start)) / length;
                expect(Math.abs(p.value - expected)).toBeLessThanOrEqual(1e-12);
              }
            }

            // At least one point in every block the ramp touches (blocks on the host grid from sample 0).
            const firstBlock = Math.floor(start / blockSize);
            const lastBlock = Math.floor((start + length) / blockSize);
            const blocksWithPoints = new Set(points.map((p) => Math.floor(p.sample / blockSize)));
            for (let b = firstBlock; b <= lastBlock; b++) expect(blocksWithPoints.has(b)).toBe(true);
          });
        }
      }
    }
  }
});

describe('FR-103 / FR-104 expansion (expandTransitions)', () => {
  it('an immediate is one entry at its sample with its value, id and transition index', async () => {
    const { ctx, calls } = makeContext({ sampleRate: 44100, firstTransition: 7 });
    const entries = await expandTransitions([{ kind: 'immediate', parameter: 'gain', value: 0.25, atMs: 333 }], ctx);
    expect(entries.length).toBe(1);
    const e = first(entries);
    expect(sampleOf(e)).toBe(14685);
    expect(e).toMatchObject({ kind: 'param', id: 0, value: 0.25, transition: 7 });
    expect(calls()).toBe(0);
  });

  it('a ramp is rampPoints from the start sample, one transition index, the given `from` read from nowhere', async () => {
    const { ctx, calls } = makeContext({ sampleRate: 48000, blockSize: 256, firstTransition: 3 });
    const entries = await expandTransitions(
      [{ kind: 'ramp', parameter: 'cutoff', from: 0.2, to: 0.8, durationMs: 500, atMs: 100 }],
      ctx,
    );
    const expected = rampPoints(4800, 0.2, 0.8, 24000, 256);
    expect(entries.map((e) => ({ sample: sampleOf(e), value: e.value }))).toEqual(
      expected.map((p) => ({ sample: p.sample, value: p.value })),
    );
    for (const e of entries) expect(e).toMatchObject({ kind: 'param', id: 2, transition: 3 });
    expect(last(entries).value).toBe(0.8);
    expect(sampleOf(last(entries))).toBe(4800 + 24000);
    expect(calls()).toBe(0);
  });

  it('a ramp without `from` starts at current()', async () => {
    const { ctx, reads } = makeContext({ hostValues: { gain: 0.35 } });
    const entries = await expandTransitions([{ kind: 'ramp', parameter: 'gain', to: 0.9, durationMs: 100, atMs: 0 }], ctx);
    expect(reads.get('gain')).toBe(1);
    expect(sampleOf(first(entries))).toBe(0);
    expect(first(entries).value).toBe(0.35);
    expect(last(entries).value).toBe(0.9);
    expect(sampleOf(last(entries))).toBe(4800);
  });

  it('two separate transitions carry two transition indices from firstTransition', async () => {
    const { ctx } = makeContext({ firstTransition: 7 });
    const entries = await expandTransitions(
      [
        { kind: 'ramp', parameter: 'gain', from: 0, to: 1, durationMs: 50, atMs: 0 },
        { kind: 'ramp', parameter: 'cutoff', from: 1, to: 0, durationMs: 50, atMs: 100 },
      ],
      ctx,
    );
    const gain = entriesOf(entries, 'gain');
    const cutoff = entriesOf(entries, 'cutoff');
    expect(gain.length).toBeGreaterThan(0);
    expect(cutoff.length).toBeGreaterThan(0);
    expect(new Set(gain.map((e) => e.transition))).toEqual(new Set([7]));
    expect(new Set(cutoff.map((e) => e.transition))).toEqual(new Set([8]));
  });
});

describe('SC-007 hold, sweep, together', () => {
  it('a hold emits no entry', async () => {
    const { ctx } = makeContext({});
    expect(await expandTransitions([{ kind: 'hold', durationMs: 250 }], ctx)).toEqual([]);
  });

  it('a hold advances the cursor by its duration', async () => {
    const { ctx } = makeContext({ sampleRate: 48000 });
    const afterOne = await expandTransitions(
      [
        { kind: 'hold', durationMs: 250 },
        { kind: 'immediate', parameter: 'gain', value: 0.3, atMs: 0 },
      ],
      ctx,
    );
    expect(afterOne.length).toBe(1);
    expect(sampleOf(first(afterOne))).toBe(12000);
    expect(first(afterOne)).toMatchObject({ id: 0, value: 0.3 });

    const afterTwo = await expandTransitions(
      [
        { kind: 'hold', durationMs: 250 },
        { kind: 'hold', durationMs: 100 },
        { kind: 'immediate', parameter: 'gain', value: 0.4, atMs: 10 },
      ],
      ctx,
    );
    expect(afterTwo.length).toBe(1);
    expect(sampleOf(first(afterTwo))).toBe(17280);
  });

  for (const halfCycles of [1, 2, 5] as const) {
    it(`a sweep of ${String(halfCycles)} half-cycles has ${String(halfCycles)} alternating monotonic runs and ends on the stated value`, async () => {
      const { ctx, calls } = makeContext({ sampleRate: 48000, blockSize: 256 });
      const entries = await expandTransitions(
        [{ kind: 'sweep', parameter: 'drive', from: 0.2, to: 0.7, durationMs: 1000, halfCycles, atMs: 0 }],
        ctx,
      );
      expect(entries.length).toBeGreaterThan(0);
      for (const e of entries) expect(e.id).toBe(4);
      for (let i = 1; i < entries.length; i++) {
        expect(sampleOf(at(entries, i))).toBeGreaterThanOrEqual(sampleOf(at(entries, i - 1)));
      }
      expect(sampleOf(first(entries))).toBe(0);
      expect(first(entries).value).toBe(0.2);
      expect(sampleOf(last(entries))).toBe(48000);
      expect(last(entries).value).toBe(halfCycles % 2 === 1 ? 0.7 : 0.2);
      for (const e of entries) {
        expect(e.value).toBeGreaterThanOrEqual(0.2);
        expect(e.value).toBeLessThanOrEqual(0.7);
      }
      const { runs, firstDirection } = monotonicRuns(entries.map((e) => e.value));
      expect(runs).toBe(halfCycles);
      expect(firstDirection).toBe(1);
      expect(calls()).toBe(0);
    });
  }

  it('together: three parameters share every sample position', async () => {
    const { ctx } = makeContext({ sampleRate: 48000, blockSize: 256, hostValues: { drive: 0.5 } });
    const entries = await expandTransitions(
      [
        {
          kind: 'together',
          items: [
            { kind: 'ramp', parameter: 'gain', from: 0.1, to: 0.9, durationMs: 300, atMs: 50 },
            { kind: 'ramp', parameter: 'cutoff', from: 0.8, to: 0.3, durationMs: 300, atMs: 50 },
            { kind: 'ramp', parameter: 'drive', to: 0.75, durationMs: 300, atMs: 50 },
          ],
        },
      ],
      ctx,
    );
    const positions = AUTOMATABLE.map((id) => entriesOf(entries, id).map(sampleOf));
    const reference = first(positions);
    expect(reference.length).toBeGreaterThan(1);
    expect(first(reference)).toBe(2400);
    expect(last(reference)).toBe(2400 + 14400);
    for (const p of positions) expect(p).toEqual(reference);
    expect(last(entriesOf(entries, 'gain')).value).toBe(0.9);
    expect(last(entriesOf(entries, 'cutoff')).value).toBe(0.3);
    expect(last(entriesOf(entries, 'drive')).value).toBe(0.75);
    expect(first(entriesOf(entries, 'drive')).value).toBe(0.5);
  });
});

describe('SC-005 (TS) ramp on a non-automatable parameter (FR-104)', () => {
  const rampOnMode: TransitionForm = { kind: 'ramp', parameter: 'mode', to: 1, durationMs: 100, atMs: 0 };
  const sweepOnMode: TransitionForm = {
    kind: 'sweep', parameter: 'mode', from: 0, to: 1, durationMs: 100, halfCycles: 2, atMs: 0,
  };

  it('a ramp rejects ramp_not_automatable and current() is never called', async () => {
    const { ctx, calls } = makeContext({});
    const result = expandTransitions([rampOnMode], ctx);
    await expect(result).rejects.toBeInstanceOf(HostAdapterError);
    await expect(result).rejects.toMatchObject({ name_: 'ramp_not_automatable' });
    expect(calls()).toBe(0);
  });

  it('a sweep rejects ramp_not_automatable', async () => {
    const { ctx, calls } = makeContext({});
    await expect(expandTransitions([sweepOnMode], ctx)).rejects.toMatchObject({ name_: 'ramp_not_automatable' });
    expect(calls()).toBe(0);
  });

  it('the refusal comes before any current() call, also for an earlier ramp that needs one', async () => {
    const { ctx, calls } = makeContext({});
    const forms: TransitionForm[] = [{ kind: 'ramp', parameter: 'gain', to: 0.9, durationMs: 100, atMs: 0 }, rampOnMode];
    await expect(expandTransitions(forms, ctx)).rejects.toMatchObject({ name_: 'ramp_not_automatable' });
    expect(calls()).toBe(0);
  });

  it('an immediate set of the same parameter is accepted', async () => {
    const { ctx } = makeContext({});
    const entries = await expandTransitions([{ kind: 'immediate', parameter: 'mode', value: 1, atMs: 0 }], ctx);
    expect(entries.length).toBe(1);
    expect(first(entries)).toMatchObject({ id: 3, value: 1 });
  });
});

describe('SC-048 current-value cache (FR-103, FR-146)', () => {
  const CACHED: Readonly<Record<(typeof AUTOMATABLE)[number], number>> = { gain: 0.2, cutoff: 0.3, drive: 0.4 };
  const HOST: Readonly<Record<(typeof AUTOMATABLE)[number], number>> = { gain: 0.61, cutoff: 0.62, drive: 0.63 };

  function seededCache(): CurrentValueCache {
    const cache = new CurrentValueCache(PARAMETER_MAP);
    for (const id of AUTOMATABLE) cache.set(id, CACHED[id]);
    return cache;
  }

  async function rampEvery(cache: CurrentValueCache): Promise<{ reads: Map<string, number>; starts: Map<string, number> }> {
    const { ctx, reads } = makeContext({ cache, hostValues: HOST });
    const entries = await expandTransitions(
      AUTOMATABLE.map((parameter) => ({ kind: 'ramp' as const, parameter, to: 0.95, durationMs: 20, atMs: 0 })),
      ctx,
    );
    const starts = new Map(AUTOMATABLE.map((id) => [id, first(entriesOf(entries, id)).value] as const));
    return { reads, starts };
  }

  it('get / set / drop of one parameter', () => {
    const cache = new CurrentValueCache(PARAMETER_MAP);
    expect(cache.get('gain')).toBeUndefined();
    cache.set('gain', 0.2);
    cache.set('cutoff', 0.3);
    expect(cache.get('gain')).toBe(0.2);
    cache.drop('gain');
    expect(cache.get('gain')).toBeUndefined();
    expect(cache.get('cutoff')).toBe(0.3);
  });

  it('a ramp after a live set of 0.2 starts at 0.2 with 0 reads', async () => {
    const cache = new CurrentValueCache(PARAMETER_MAP);
    cache.set('gain', 0.2);
    const { ctx, reads } = makeContext({ cache, hostValues: HOST });
    const entries = await expandTransitions([{ kind: 'ramp', parameter: 'gain', to: 0.9, durationMs: 100, atMs: 0 }], ctx);
    expect(reads.get('gain') ?? 0).toBe(0);
    expect(first(entries).value).toBe(0.2);
    expect(last(entries).value).toBe(0.9);
  });

  const dropAllCases: readonly { readonly name: string; readonly apply: (cache: CurrentValueCache) => void }[] = [
    { name: 'the preset.load reply', apply: (c) => { c.dropAll(); } },
    { name: 'the state.apply reply', apply: (c) => { c.dropAll(); } },
    { name: 'the state.reset reply', apply: (c) => { c.dropAll(); } },
    { name: 'dropAll (resetToKnownState)', apply: (c) => { c.dropAll(); } },
    {
      name: 'plugin.restart with kParamValuesChanged',
      apply: (c) => { c.onHostEvent(restart(K_PARAM_VALUES_CHANGED, ['kParamValuesChanged'])); },
    },
    {
      name: 'plugin.restart with kParamValuesChanged and kLatencyChanged',
      apply: (c) => {
        c.onHostEvent(restart(K_PARAM_VALUES_CHANGED | K_LATENCY_CHANGED, ['kParamValuesChanged', 'kLatencyChanged']));
      },
    },
  ];

  for (const { name, apply } of dropAllCases) {
    it(`after ${name} the next ramp of every parameter reads once and starts at the host's value`, async () => {
      const cache = seededCache();
      apply(cache);
      for (const id of AUTOMATABLE) expect(cache.get(id)).toBeUndefined();
      const { reads, starts } = await rampEvery(cache);
      for (const id of AUTOMATABLE) {
        expect(reads.get(id)).toBe(1);
        expect(starts.get(id)).toBe(HOST[id]);
        expect(starts.get(id)).not.toBe(CACHED[id]);
      }
    });
  }

  it('a plugin.edit of X drops X only', async () => {
    const cache = seededCache();
    cache.onHostEvent(pluginEdit(0 as VstParamId, 0.77));
    expect(cache.get('gain')).toBeUndefined();
    expect(cache.get('cutoff')).toBe(0.3);
    expect(cache.get('drive')).toBe(0.4);
    const { reads, starts } = await rampEvery(cache);
    expect(reads.get('gain')).toBe(1);
    expect(starts.get('gain')).toBe(HOST.gain);
    expect(reads.get('cutoff') ?? 0).toBe(0);
    expect(reads.get('drive') ?? 0).toBe(0);
    expect(starts.get('cutoff')).toBe(0.3);
    expect(starts.get('drive')).toBe(0.4);
  });

  it('a plugin.restart with only kLatencyChanged drops nothing', async () => {
    const cache = seededCache();
    cache.onHostEvent(restart(K_LATENCY_CHANGED, ['kLatencyChanged']));
    for (const id of AUTOMATABLE) expect(cache.get(id)).toBe(CACHED[id]);
    const { reads, starts } = await rampEvery(cache);
    for (const id of AUTOMATABLE) {
      expect(reads.get(id) ?? 0).toBe(0);
      expect(starts.get(id)).toBe(CACHED[id]);
    }
  });
});
