// Controller movements, pure (specs/krate-demo-phase25/plan.md sections 3.11 and 3.12; tasks.md correction 7): their
// order, where each one starts, the pedal, and the neutral facts the rules are made of. It knows no rule ID and no
// message. Signatures frozen by specs/krate-demo-phase25/tasks.md T005.

import type { ControllerType } from '../host/midi.ts';
import type { MidiEntry, MidiIndex } from './catalog.ts';
import { comparePointers } from './pointer.ts';

export interface ResolvedController {
  readonly path: string;              // the action, or the event of a play_events
  readonly target: number; readonly type: ControllerType; readonly controller?: number; readonly channel: number;
  readonly startMs: number; readonly endMs: number;      // equal for an instant movement
  readonly from: number; readonly to: number;            // MIDI numbers of this movement's own type
  readonly defaultNumber: number; readonly name: string;
}

/** One movement as the walk collects it, in file order. `eventIndex` is -1 for an action. */
export interface ControllerMovement {
  readonly path: string; readonly actionIndex: number; readonly eventIndex: number; readonly channel: number;
  readonly startMs: number; readonly endMs: number; readonly to: number; readonly entry: MidiEntry;
}
export interface ControllerClear { readonly path: string; readonly actionIndex: number; readonly atMs: number }

/** MIDI's controller number of the sustain pedal. */
const SUSTAIN = 64;

/** The largest number of a controller: 7 bits, a bend 14. */
function largest(type: ControllerType): number {
  return type === 'pitchBend' ? 16383 : 127;
}

/**
 * The movements by time, then file order, each with the number it starts from: the last `to` of its target before it in
 * this order, in proportion when the two controllers differ in size, else its default. A clear empties that memory, so
 * the caller passes only the clears that put controllers back (`load_preset`, `program_change`).
 */
export function resolveControllers(
  movements: readonly ControllerMovement[], clears: readonly ControllerClear[],
): readonly ResolvedController[] {
  const steps = [
    ...movements.map((m) => ({ atMs: m.startMs, action: m.actionIndex, event: m.eventIndex, movement: m })),
    ...clears.map((c) => ({ atMs: c.atMs, action: c.actionIndex, event: -1, movement: undefined })),
  ].sort((a, b) => a.atMs - b.atMs || a.action - b.action || a.event - b.event);

  const last = new Map<number, { readonly to: number; readonly max: number }>();
  const out: ResolvedController[] = [];
  for (const { movement: m } of steps) {
    if (m === undefined) {
      last.clear();
      continue;
    }
    const { type, controller, target, name, default: defaultNumber } = m.entry;
    const max = largest(type);
    const before = last.get(target);
    out.push({
      path: m.path, target, type, ...(controller === undefined ? {} : { controller }), channel: m.channel,
      startMs: m.startMs, endMs: m.endMs,
      from: before === undefined ? defaultNumber : Math.round((before.to * max) / before.max), to: m.to,
      defaultNumber, name,
    });
    last.set(target, { to: m.to, max });
  }
  return out;
}

export interface PedalTarget {
  readonly target: number; readonly channels: ReadonlySet<number>;
  /** `pressedBy` is the movement that last took the pedal from up to down, movement by movement in file order. */
  readonly intervals: readonly { readonly downMs: number; readonly upMs: number | null; readonly pressedBy: string }[];
  /** How the last movement leaves it; `lifted_in_group` is case C3 with the time of that group. */
  readonly end: { readonly state: 'up' | 'down' } | { readonly state: 'lifted_in_group'; readonly atMs: number };
}

/** The states one movement gives the pedal: a ramp from or to down is down from its start (plan section 3.12). */
function pedalStates(c: ResolvedController): readonly { readonly atMs: number; readonly path: string; readonly down: boolean }[] {
  const down = (number: number): boolean => 2 * number > largest(c.type);
  const end = { atMs: c.endMs, path: c.path, down: down(c.to) };
  return c.startMs === c.endMs ? [end] : [{ atMs: c.startMs, path: c.path, down: down(c.from) || down(c.to) }, end];
}

function pedalTarget(target: number, channels: ReadonlySet<number>, controllers: readonly ResolvedController[]): PedalTarget {
  const states = controllers.filter((c) => c.target === target).flatMap(pedalStates)
    .sort((a, b) => a.atMs - b.atMs || comparePointers(a.path, b.path));
  const intervals: { downMs: number; upMs: number | null; pressedBy: string }[] = [];
  let end: PedalTarget['end'] = { state: 'up' };
  let downMs: number | null = null;
  let down = false; // after each single movement; a group counts as down when any of it is
  let pressedBy = '';
  for (const [atMs, group] of Map.groupBy(states, (s) => s.atMs)) {
    for (const s of group) {
      if (s.down && !down) pressedBy = s.path;
      down = s.down;
    }
    if (group.some((s) => s.down)) {
      downMs ??= atMs;
      end = down ? { state: 'down' } : { state: 'lifted_in_group', atMs };
    } else {
      if (downMs !== null) intervals.push({ downMs, upMs: atMs, pressedBy });
      downMs = null;
      end = { state: 'up' };
    }
  }
  if (downMs !== null) intervals.push({ downMs, upMs: null, pressedBy });
  return { target, channels, intervals, end };
}

/** Every target that controller 64 reaches, on the channels where it does, also one that never moves. */
export function pedalTargets(controllers: readonly ResolvedController[], midi: MidiIndex): readonly PedalTarget[] {
  return midi.controllers.filter((e) => e.type === 'controlChange' && e.controller === SUSTAIN)
    .map((e) => pedalTarget(e.target, e.channels, controllers));
}

/** When a note is silent (FR-038): the latest of the pedals that hold it at its note-off, else its own release. */
export function soundsUntil(
  noteOffMs: number, channel: number, releaseMs: number, segmentEndMs: number, pedals: readonly PedalTarget[],
): number {
  const times = pedals.filter((p) => p.channels.has(channel)).flatMap((p) => {
    const hold = p.intervals.find((i) => i.downMs <= noteOffMs && (i.upMs === null || noteOffMs < i.upMs));
    if (hold === undefined) return [];
    if (hold.upMs !== null) return [hold.upMs + releaseMs];
    if (p.end.state === 'lifted_in_group') return [Math.max(segmentEndMs, Math.max(p.end.atMs, noteOffMs) + releaseMs)];
    return [segmentEndMs];
  });
  return times.length === 0 ? noteOffMs + releaseMs : Math.max(...times);
}

/** Neutral facts, no rule ID and no message. Paths as the table of plan section 3.12. */
export type ControllerFact =
  | { readonly kind: 'pedal_down_at_end' | 'away_at_end' | 'past_end' | 'overlap' | 'ramp_at_clear' | 'away_at_clear';
      readonly path: string; readonly controller: ResolvedController; readonly other?: ResolvedController };

const isRamp = (c: ResolvedController): boolean => c.endMs > c.startMs;

/** Whether two movements of one target contradict each other; `earlier` stands first in the file (C2). */
function contradict(earlier: ResolvedController, later: ResolvedController): boolean {
  if (isRamp(earlier) && isRamp(later)) return earlier.startMs < later.endMs && later.startMs < earlier.endMs;
  if (isRamp(earlier)) return earlier.startMs <= later.startMs && later.startMs < earlier.endMs;
  return later.startMs < earlier.startMs && earlier.startMs < later.endMs; // never for two instant movements
}

/** The movement that leaves the target at its value: the last to end, equal times by file order. */
function lastOf(moves: readonly ResolvedController[]): ResolvedController | undefined {
  return [...moves].sort((a, b) => a.endMs - b.endMs || comparePointers(a.path, b.path)).at(-1);
}

/**
 * The facts of one segment. An overlap names the movement later in the file, with the first one it contradicts as
 * `other`. Every clear given is judged for both facts, at most one per target: a caller that also passes instant sets of
 * non-automatable parameters drops their `away_at_clear` (FR-036).
 */
export function controllerFacts(
  controllers: readonly ResolvedController[], pedals: readonly PedalTarget[], clears: readonly ControllerClear[],
  segmentEndMs: number,
): readonly ControllerFact[] {
  const out: ControllerFact[] = [];
  const isAway = (c: ResolvedController | undefined): c is ResolvedController => c !== undefined && c.to !== c.defaultNumber;
  const inFile = [...controllers].sort((a, b) => comparePointers(a.path, b.path));

  for (const [target, moves] of Map.groupBy(inFile, (c) => c.target)) {
    const pedal = pedals.find((p) => p.target === target);
    const press = pedal?.end.state === 'down' ? moves.find((c) => c.path === pedal.intervals.at(-1)?.pressedBy) : undefined;
    const last = lastOf(moves);
    if (press !== undefined) out.push({ kind: 'pedal_down_at_end', path: press.path, controller: press });
    else if (isAway(last)) out.push({ kind: 'away_at_end', path: last.path, controller: last });

    moves.forEach((later, k) => {
      if (later.endMs > segmentEndMs) out.push({ kind: 'past_end', path: later.path, controller: later });
      const other = moves.slice(0, k).find((earlier) => contradict(earlier, later));
      if (other !== undefined) out.push({ kind: 'overlap', path: later.path, controller: later, other });
    });
  }

  for (const clear of clears) {
    const isBefore = (atMs: number, path: string): boolean =>
      atMs < clear.atMs || (atMs === clear.atMs && comparePointers(path, clear.path) < 0);
    for (const moves of Map.groupBy(inFile, (c) => c.target).values()) {
      const ramp = moves.find((c) => isRamp(c) && c.endMs > clear.atMs && isBefore(c.startMs, c.path));
      const last = lastOf(moves.filter((c) => isBefore(c.endMs, c.path)));
      if (ramp !== undefined) out.push({ kind: 'ramp_at_clear', path: clear.path, controller: ramp });
      else if (isAway(last)) out.push({ kind: 'away_at_clear', path: clear.path, controller: last });
    }
  }
  return out;
}
