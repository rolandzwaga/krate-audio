// Run-time ramp starts and every transition's before-value (specs/krate-demo-phase10/spec.md DS4 step 5, DS5 "before",
// FR-022; plan section 3.6, PD17, R2; tasks.md correction 7: the `EntryApplier` performs the verified reset, the entry
// and the entry-hash check, so no baseline hash is passed here). Every read happens before the take. Signatures frozen
// by tasks.md T002; bodies are T014's.

import type { HostAdapter } from '../host/index.ts';
import type { CompiledSegment, CompiledTransition } from './compile.ts';
import { EngineError } from './errors.ts';

export interface StartValue {
  readonly transitionIndex: number;          // index into seg.transitions
  readonly parameter: string;
  readonly clearedBy: string;                // the clearing action's path, or 'entry'
  readonly value: number; readonly valueString: string;
}
export interface BeforeValue { readonly value: number; readonly valueString: string; readonly source: 'read_stopped' | 'derived' }
export interface StartValuesResult {
  readonly starts: readonly StartValue[];                       // → log runTimeStarts[]
  readonly before: ReadonlyMap<number, BeforeValue>;            // per transition index
  readonly reads: number;                                       // param.get count (all before the take)
}

/** The verified reset, then the entry, then the check that the entry hash equals the attempt's; rejects otherwise. */
export type EntryApplier = () => Promise<void>;

/** An action's pointer (`/segments/<i>/actions/<j>`, src/engine/failure.ts:19); the group is `j`. */
const ACTION_PATH = /^\/segments\/(?:0|[1-9][0-9]*)\/actions\/(0|[1-9][0-9]*)$/;

function actionIndex(path: string): number {
  const m = ACTION_PATH.exec(path);
  if (m === null) throw new EngineError('invariant', `${path} is not an action path of the compiled segment`);
  return Number(m[1]);
}

/** The parameter a compiled transition changes; the compiler emits no `hold` and no `together` (compile.ts:57-77). */
function parameterOf(t: CompiledTransition): string {
  if (t.kind === 'hold' || t.kind === 'together') {
    throw new EngineError('invariant', `${t.path}: the compiler emits no ${t.kind} transition`);
  }
  return t.parameter;
}

/** One step of the file-order walk: the resting value of a transition, or a live `load_preset`. */
type WalkStep =
  | { readonly j: number; readonly kind: 'rest'; readonly parameter: string; readonly value: number }
  | { readonly j: number; readonly kind: 'load'; readonly presetId: string };

/**
 * Where a transition rests (src/validator/timeline.ts:33-40, :153): an immediate's `value`, a ramp's `to`, a sweep's
 * `to` when `halfCycles` is odd and `from` when it is even.
 */
export function restingValue(form: CompiledTransition): number {
  switch (form.kind) {
    case 'immediate':
      return form.value;
    case 'ramp':
      return form.to;
    case 'sweep':
      return form.halfCycles % 2 === 1 ? form.to : form.from;
    case 'hold':
    case 'together':
      throw new RangeError(`${form.path}: a ${form.kind} has no resting value`);
  }
}

/**
 * Plan section 3.6, one pass per span (PD17). A span (`seg.spans`, compile.ts:39) starts at the transition where the
 * validator's span number changes (src/validator/timeline.ts:117-196): after a live `load_preset`, or at an instant set
 * of a non-automatable parameter. Each pass:
 * 1. span ≥ 1: `entry()` (the verified reset and the entry again);
 * 2. the file-order walk over every action before the span's first transition: each earlier transition's resting value
 *    and each earlier live `load_preset`, in the order the take applies them; a `captureState()` flushes it;
 * 3. when the span's first transition is an instant set (the clearing set, or a set right after a load), its parameter
 *    is read in that state, then the set is applied and flushed;
 * 4. the first change of each parameter in the span is read (`read_stopped`; a `fromAtRunTime` ramp takes its start
 *    from that read); a later change of the same parameter in the span gets the earlier change's resting value
 *    (`derived`).
 * After the last span, `entry()` once more. An applier or host rejection propagates. No read is made outside the passes.
 */
export async function resolveStartValues(host: HostAdapter, seg: CompiledSegment, entry: EntryApplier): Promise<StartValuesResult> {
  const starts: StartValue[] = [];
  const before = new Map<number, BeforeValue>();
  let reads = 0;
  const read = (parameter: string): ReturnType<HostAdapter['getParameterDisplay']> => {
    reads++;
    return host.getParameterDisplay(parameter);
  };

  const loads: { readonly j: number; readonly path: string; readonly presetId: string }[] = [];
  for (const a of seg.liveActions) {
    if (a.type !== 'load_preset') continue;
    if (a.presetId === undefined) throw new EngineError('invariant', `the load_preset at ${a.path} has no presetId`);
    loads.push({ j: actionIndex(a.path), path: a.path, presetId: a.presetId });
  }

  for (const [k, first] of seg.spans.entries()) {
    const end = seg.spans[k + 1] ?? seg.transitions.length;
    const opening = seg.transitions[first];
    if (opening === undefined) throw new EngineError('invariant', `span ${String(k)} starts past the transitions`);
    const openingJ = actionIndex(opening.path);
    if (k > 0) await entry();

    // 2. The walk, in file order.
    const loadsBefore = loads.filter((l) => l.j < openingJ);
    const steps: WalkStep[] = [
      ...seg.transitions.slice(0, first).map((t) => ({ j: actionIndex(t.path), kind: 'rest' as const, parameter: parameterOf(t), value: restingValue(t) })),
      ...loadsBefore.map((l) => ({ j: l.j, kind: 'load' as const, presetId: l.presetId })),
    ].sort((a, b) => a.j - b.j);
    for (const step of steps) {
      if (step.kind === 'load') await host.loadPreset(step.presetId);
      else await host.setParameter(step.parameter, step.value);
    }
    if (steps.length > 0) await host.captureState();

    const clearedBy = clearingActionOf(seg, first, openingJ, loadsBefore.at(-1));

    // 3 and 4. The reads.
    const lastChange = new Map<string, number>();
    for (let i = first; i < end; i++) {
      const t = seg.transitions[i];
      if (t === undefined) break;
      const parameter = parameterOf(t);
      const earlier = lastChange.get(parameter);
      const earlierForm = earlier === undefined ? undefined : seg.transitions[earlier];
      if (earlierForm !== undefined) {
        const value = restingValue(earlierForm);
        before.set(i, { value, valueString: String(value), source: 'derived' });
      } else {
        const { value, valueString } = await read(parameter);
        before.set(i, { value, valueString, source: 'read_stopped' });
        if (t.fromAtRunTime === true) starts.push({ transitionIndex: i, parameter, clearedBy, value, valueString });
      }
      lastChange.set(parameter, i);
      if (i === first && t.kind === 'immediate') {
        await host.setParameter(parameter, t.value);
        await host.captureState();
      }
    }
  }
  if (seg.spans.length > 0) await entry();
  return { starts, before, reads };
}

/**
 * The action that cleared the span starting at transition `first` (FR-022's `clearedBy`). The compiled segment does not
 * carry which parameters are automatable, so the clearing set is recognised from the span boundary: an instant set at
 * a boundary with no live load since the previous transition can only be the non-automatable set that opened it; at
 * the segment's first transition it is when the entry clears nothing (no preset, no parameters), since a run-time
 * start in that span needs a clear. Otherwise the latest live load before the span, else the entry.
 */
function clearingActionOf(
  seg: CompiledSegment, first: number, openingJ: number, lastLoad: { readonly j: number; readonly path: string } | undefined,
): string {
  const opening = seg.transitions[first];
  const previous = first > 0 ? seg.transitions[first - 1] : undefined;
  const previousJ = previous === undefined ? -1 : actionIndex(previous.path);
  const loadSincePrevious = lastLoad !== undefined && lastLoad.j > previousJ && lastLoad.j < openingJ;
  const entryClearsNothing = seg.entry.presetId === undefined && seg.entry.parameters.length === 0;
  if (opening?.kind === 'immediate' && !loadSincePrevious && (first > 0 || entryClearsNothing)) return opening.path;
  return lastLoad?.path ?? 'entry';
}
