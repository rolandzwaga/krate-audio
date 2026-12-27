// Live holds on a resolved segment, pure (specs/krate-demo-phase14/plan.md section 3.3, PD1; spec DS7): the one module
// `compile` and `runAttempt` share, so both move the same items by the same time. It does not judge whether a point is
// allowed; `compile` does.

import { waitEndMs } from '../validator/timeline.ts';
import type { ResolvedSegment, SegmentHold } from '../validator/timeline.ts';

/** Each hold with its moment in the segment's own times: a marker's own time, a wait's end, or the segment's end. */
export function holdMoments(resolved: ResolvedSegment, holds: readonly SegmentHold[]):
  readonly { readonly actionIndex: number | null; readonly atMs: number; readonly holdMs: number }[] {
  return holds.map(({ actionIndex, holdMs }) => {
    if (actionIndex === null) return { actionIndex, atMs: resolved.durationMs, holdMs };
    const action = resolved.actions[actionIndex];
    const atMs = action?.type === 'capture_marker' ? action.atMs : waitEndMs(resolved, actionIndex);
    return { actionIndex, atMs, holdMs };
  });
}

/** The time added before moment `atMs` of action `j`: every hold at an earlier action or at an earlier moment. */
export function shiftAt(moments: ReturnType<typeof holdMoments>, j: number, atMs: number): number {
  return moments.reduce(
    (sum, h) => ((h.actionIndex !== null && h.actionIndex < j) || h.atMs < atMs ? sum + h.holdMs : sum), 0);
}

/** The action a resolved item belongs to: its path is `/segments/i/actions/j`, or below it for a `play_events` note. */
const actionIndexOf = (path: string): number => Number(path.split('/')[4]);

/** The segment with its holds applied; the same object when the list is empty. */
export function applyHolds(resolved: ResolvedSegment, holds: readonly SegmentHold[]): ResolvedSegment {
  if (holds.length === 0) return resolved;
  const moments = holdMoments(resolved, holds);
  const moved = (j: number, atMs: number): number => atMs + shiftAt(moments, j, atMs);
  return {
    ...resolved,
    durationMs: holds.reduce((sum, h) => sum + h.holdMs, resolved.durationMs),
    actions: resolved.actions.map((a) => ({
      ...a, atMs: moved(a.index, a.atMs), ...(a.endMs === undefined ? {} : { endMs: moved(a.index, a.endMs) }),
    })),
    transitions: resolved.transitions.map((t) => {
      const j = actionIndexOf(t.path);
      return { ...t, startMs: moved(j, t.startMs), endMs: moved(j, t.endMs) };
    }),
    controllers: resolved.controllers.map((c) => {
      const j = actionIndexOf(c.path);
      return { ...c, startMs: moved(j, c.startMs), endMs: moved(j, c.endMs) };
    }),
    notes: resolved.notes.map((n) => {
      const j = actionIndexOf(n.path);
      return { ...n, onMs: moved(j, n.onMs), offMs: moved(j, n.offMs), soundsUntilMs: moved(j, n.soundsUntilMs) };
    }),
    markers: resolved.markers.map((m) => ({ ...m, atMs: moved(actionIndexOf(m.path), m.atMs) })),
    clears: resolved.clears.map((c) => ({ ...c, atMs: moved(actionIndexOf(c.path), c.atMs) })),
  };
}
