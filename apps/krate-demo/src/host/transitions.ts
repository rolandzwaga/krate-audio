// Transitions to `param` entries in samples (specs/krate-demo-phase5/plan.md section 3.21 `transitions.ts`; DS3,
// FR-103, FR-104, FR-146, PD7). The one module Phase 7's schedule compiler reuses (T060).

import { HostAdapterError } from './errors.ts';
import type { WireParamEntry } from './protocol.ts';
import type { HostEvent, ParameterIdMap, VstParamId } from './types.ts';

export type TransitionForm =
  | { readonly kind: 'immediate'; readonly parameter: string; readonly value: number; readonly atMs: number }
  | { readonly kind: 'ramp'; readonly parameter: string; readonly to: number; readonly durationMs: number; readonly atMs: number; readonly from?: number }
  | { readonly kind: 'hold'; readonly durationMs: number }
  | { readonly kind: 'sweep'; readonly parameter: string; readonly from: number; readonly to: number; readonly durationMs: number; readonly halfCycles: number; readonly atMs: number }
  | { readonly kind: 'together'; readonly items: readonly (TransitionForm & { readonly kind: 'immediate' | 'ramp' | 'sweep' })[] };

type ParameterForm = TransitionForm & { readonly kind: 'immediate' | 'ramp' | 'sweep' };

// VST3 RestartFlags::kParamValuesChanged (extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:134).
const K_PARAM_VALUES_CHANGED = 1 << 2;

/** `Math.round(ms * sr / 1000)`, ms ≥ 0 (DS10). */
export function msToSamples(ms: number, sampleRate: number): number {
  if (!(ms >= 0)) throw new RangeError(`a time must be a non-negative number of ms, got ${String(ms)}`);
  return Math.round((ms * sampleRate) / 1000);
}

/** PD7: `min(blockSize, max(64, ceil(blockSize / 16)))`. */
export function rampPointStep(blockSize: number): number {
  return Math.min(blockSize, Math.max(64, Math.ceil(blockSize / 16)));
}

/**
 * PD7's points of a linear ramp: `start, start + s, start + 2s, ...` below `start + L`, then exactly `target` at exactly
 * `start + L`. A ramp of 0 samples is the one end point.
 */
export function rampPoints(
  startSample: number,
  from: number,
  to: number,
  lengthSamples: number,
  blockSize: number,
): readonly { sample: number; value: number }[] {
  const points: { sample: number; value: number }[] = [];
  const step = rampPointStep(blockSize);
  for (let offset = 0; offset < lengthSamples; offset += step) {
    points.push({ sample: startSample + offset, value: from + ((to - from) * offset) / lengthSamples });
  }
  points.push({ sample: startSample + lengthSamples, value: to });
  return points;
}

/**
 * The adapter's cached current value per semantic parameter ID (FR-103), dropped on FR-146's events. The map resolves
 * a `plugin.edit`'s VST ID to the semantic ID whose value it drops.
 */
export class CurrentValueCache {
  readonly #values = new Map<string, number>();
  readonly #semanticIdOf = new Map<number, string>();

  constructor(parameterMap: ParameterIdMap) {
    for (const { semanticId, vstId } of parameterMap.entries) this.#semanticIdOf.set(vstId, semanticId);
  }

  get(id: string): number | undefined {
    return this.#values.get(id);
  }

  set(id: string, v: number): void {
    this.#values.set(id, v);
  }

  drop(id: string): void {
    this.#values.delete(id);
  }

  /** Every parameter: the adapter calls this on the `preset.load`, `state.apply` and `state.reset` replies (FR-146). */
  dropAll(): void {
    this.#values.clear();
  }

  /** FR-146's notifications: `plugin.restart` with `kParamValuesChanged` drops all, a `plugin.edit` drops its parameter. */
  onHostEvent(e: HostEvent): void {
    if (e.method === 'plugin.restart') {
      if ((e.params.flags & K_PARAM_VALUES_CHANGED) !== 0) this.dropAll();
    } else if (e.method === 'plugin.edit') {
      const semanticId = this.#semanticIdOf.get(e.params.id);
      if (semanticId !== undefined) this.drop(semanticId);
    }
  }
}

export interface ExpandContext {
  readonly sampleRate: number;
  readonly blockSize: number;
  readonly firstTransition: number;
  resolve(semanticId: string): { vstId: VstParamId; canAutomate: boolean };
  current(semanticId: string): Promise<number>;
}

/**
 * Expands the forms in order (DS3). Every form's `atMs` counts from the millisecond cursor, which only a hold advances;
 * each sample position rounds once. Each immediate, ramp, sweep and `together` member is one transition, numbered from
 * `ctx.firstTransition` (FR-104). A ramp without `from` starts at the target an earlier form of this call gave the
 * parameter, else at `ctx.current()` (FR-103). Every ramp and sweep is checked for `canAutomate` before the first
 * `current()` call (FR-104).
 */
export async function expandTransitions(forms: readonly TransitionForm[], ctx: ExpandContext): Promise<readonly WireParamEntry[]> {
  const steps: { readonly form: ParameterForm; readonly cursorMs: number; readonly vstId: VstParamId }[] = [];
  let cursorMs = 0;
  for (const form of forms) {
    if (form.kind === 'hold') {
      msToSamples(form.durationMs, ctx.sampleRate);
      cursorMs += form.durationMs;
      continue;
    }
    for (const item of form.kind === 'together' ? form.items : [form]) {
      const { vstId, canAutomate } = ctx.resolve(item.parameter);
      if (item.kind !== 'immediate' && !canAutomate) {
        throw new HostAdapterError(
          'ramp_not_automatable',
          `a ${item.kind} of parameter ${item.parameter} is refused: it is not automatable (FR-104)`,
          { parameter: item.parameter },
        );
      }
      if (item.kind === 'sweep' && !(Number.isInteger(item.halfCycles) && item.halfCycles >= 1)) {
        throw new RangeError(`a sweep needs a positive whole number of half-cycles, got ${String(item.halfCycles)}`);
      }
      steps.push({ form: item, cursorMs, vstId });
    }
  }

  const entries: WireParamEntry[] = [];
  const lastTarget = new Map<string, number>();
  let transition = ctx.firstTransition;
  for (const { form, cursorMs: baseMs, vstId } of steps) {
    const start = msToSamples(baseMs + form.atMs, ctx.sampleRate);
    const push = (sample: number, value: number): void => {
      entries.push({ sample, kind: 'param', id: vstId, value, transition });
    };
    switch (form.kind) {
      case 'immediate':
        push(start, form.value);
        lastTarget.set(form.parameter, form.value);
        break;
      case 'ramp': {
        const from = form.from ?? lastTarget.get(form.parameter) ?? (await ctx.current(form.parameter));
        const length = msToSamples(form.durationMs, ctx.sampleRate);
        for (const p of rampPoints(start, from, form.to, length, ctx.blockSize)) push(p.sample, p.value);
        lastTarget.set(form.parameter, form.to);
        break;
      }
      case 'sweep': {
        // `halfCycles` consecutive ramps alternating ends; each joint is the previous ramp's end point, emitted once.
        const length = msToSamples(form.durationMs, ctx.sampleRate);
        let segmentStart = 0;
        for (let k = 0; k < form.halfCycles; k++) {
          const segmentEnd = Math.round(((k + 1) * length) / form.halfCycles);
          const [a, b] = k % 2 === 0 ? [form.from, form.to] : [form.to, form.from];
          const points = rampPoints(start + segmentStart, a, b, segmentEnd - segmentStart, ctx.blockSize);
          for (const p of k > 0 && points.length > 1 ? points.slice(1) : points) push(p.sample, p.value);
          segmentStart = segmentEnd;
        }
        lastTarget.set(form.parameter, form.halfCycles % 2 === 1 ? form.to : form.from);
        break;
      }
    }
    transition++;
  }
  return entries;
}
