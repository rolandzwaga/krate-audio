// The one timeline resolver (specs/krate-demo-phase7/plan.md section 3.8, PD5, PD6, PD7, PD8; spec DS4 to DS11): a
// structurally valid segment resolved once (cursor, transitions, notes, markers, clears), read by the semantic and
// quality phases, the report's outline and the compiler, so none of them can disagree about a time.

import type { MidiEvent } from '../host/midi.ts';
import type { CatalogIndex } from './catalog.ts';
import { finding } from './findings.ts';
import type { Allowed, Finding } from './findings.ts';
import type { PluginFacts, RunConfiguration } from './host-profile.ts';
import { LIMITS } from './limits.ts';
import { comparePointers, pointer, resolvePointer } from './pointer.ts';
import type { RuleId } from './rules.ts';
import { TIMING_CLASS } from './types.ts';
import type { ActionType, DemoFileAction, DemoFileSegment, TimingClass } from './types.ts';

export interface ReleaseModel { readonly releaseMs: number; readonly fromPluginTail: boolean }

/** VST3 kInfiniteTail (extern/vst3sdk/pluginterfaces/vst/ivstaudioprocessor.h:168): not a finite tail. */
const K_INFINITE_TAIL = 4294967295;

/** Math.ceil(tail * 1000 / sampleRate) when tailSamples parses to a finite integer below 4294967295 (kInfiniteTail,
 *  extern/vst3sdk/pluginterfaces/vst/ivstaudioprocessor.h:168); else LIMITS.releaseAllowanceMs. */
export function releaseModel(run: RunConfiguration, facts: PluginFacts | undefined): ReleaseModel {
  const tail = facts?.tailSamples;
  if (tail !== undefined && /^[0-9]+$/.test(tail)) {
    const samples = Number(tail);
    if (Number.isSafeInteger(samples) && samples < K_INFINITE_TAIL) {
      return { releaseMs: Math.ceil((samples * 1000) / run.sampleRate), fromPluginTail: true };
    }
  }
  return { releaseMs: LIMITS.releaseAllowanceMs, fromPluginTail: false };
}

export interface ResolvedTransition {
  readonly path: string; readonly parameterId: string; readonly kind: 'immediate' | 'ramp' | 'sweep';
  readonly startMs: number; readonly endMs: number;   // immediate: endMs === startMs
  readonly value?: number; readonly to?: number; readonly from?: number; readonly halfCycles?: number;
  readonly fromAtRunTime: boolean;                     // a ramp after a clear with no set since (DS6)
  readonly restsAt: number;                            // value / to / (odd halfCycles ? to : from)
  readonly span: number;                               // PD6
}
export interface ResolvedNote {
  readonly path: string; readonly channel: number; readonly note: number;
  readonly onMs: number; readonly offMs: number; readonly soundsUntilMs: number; // offMs + release
}
export interface ResolvedAction {
  readonly path: string; readonly index: number; readonly type: ActionType; readonly action?: string;
  readonly atMs: number; readonly endMs?: number; readonly timingClass: TimingClass | null;
}
export interface ResolvedMarker { readonly path: string; readonly marker: string; readonly atMs: number; readonly holdable: boolean }
export interface ResolvedSegment {
  readonly index: number; readonly id: string; readonly startTimeMs: number; readonly durationMs: number;
  readonly actions: readonly ResolvedAction[]; readonly transitions: readonly ResolvedTransition[];
  readonly notes: readonly ResolvedNote[]; readonly markers: readonly ResolvedMarker[];
  readonly clears: readonly { readonly path: string; readonly atMs: number; readonly kind: 'load_preset' | 'non_automatable_set' }[];
  readonly entry: { readonly presetId?: string; readonly parameters: readonly { readonly parameterId: string; readonly value: number }[] };
}

/** A live hold point (krate-demo-phase14 DS6). `actionIndex` names a wait or a marker; null is the segment's end. */
export interface HoldPointRef { readonly actionIndex: number | null; readonly marker: string | null }
export interface HoldPoint extends HoldPointRef { readonly atMs: number }
export interface SegmentHold { readonly actionIndex: number | null; readonly holdMs: number }

/**
 * The moment the wait at `actionIndex` ends: the next action's `atMs`, or the segment's `durationMs` for the last
 * action. Only `wait` advances the cursor (DS4).
 */
export function waitEndMs(resolved: ResolvedSegment, actionIndex: number): number {
  return resolved.actions[actionIndex + 1]?.atMs ?? resolved.durationMs;
}

/** The index of the action a path lies in: `/segments/<i>/actions/<j>`, or a member below it (a note's event). */
function actionIndexOf(path: string): number {
  return Number(path.split('/')[4]);
}

/**
 * Whether nothing of an action before `actionIndex` runs at `t`: `holdable`'s three intervals (`resolveSegment`),
 * without the actions that start right after the wait, because a hold moves those (DS6).
 */
function quietBefore(resolved: ResolvedSegment, actionIndex: number, t: number): boolean {
  const earlier = (x: { readonly path: string }): boolean => actionIndexOf(x.path) < actionIndex;
  return !resolved.notes.some((n) => earlier(n) && n.onMs <= t && t < n.soundsUntilMs) &&
    !resolved.transitions.some((x) => earlier(x) && x.startMs <= t && t < x.endMs) &&
    !resolved.actions.some((x) => x.timingClass === 'must_complete' && x.index < actionIndex &&
      x.atMs <= t && t < x.atMs + LIMITS.settleMs);
}

/**
 * Where time may be added while recording, in time order, one entry per moment (specs/krate-demo-phase14/plan.md
 * section 3.2; spec DS6): the end of each quiet wait, each holdable marker and the segment's end. Points at one moment
 * count once, as the end, else the first marker, else the wait.
 */
export function liveHoldPoints(resolved: ResolvedSegment): readonly HoldPoint[] {
  const markers = new Map(resolved.markers.map((m) => [m.path, m]));
  // In file order the moments never go back, so the insertion order is the time order.
  const points = new Map<number, HoldPoint>();
  for (const a of resolved.actions) {
    if (a.type === 'wait') {
      const atMs = waitEndMs(resolved, a.index);
      if (!points.has(atMs) && quietBefore(resolved, a.index, atMs)) {
        points.set(atMs, { actionIndex: a.index, marker: null, atMs });
      }
      continue;
    }
    const m = markers.get(a.path);
    if (m?.holdable === true && (points.get(m.atMs)?.marker ?? null) === null) {
      points.set(m.atMs, { actionIndex: a.index, marker: m.marker, atMs: m.atMs });
    }
  }
  points.set(resolved.durationMs, { actionIndex: null, marker: null, atMs: resolved.durationMs });
  return [...points.values()];
}

/**
 * Pairs each `noteOn` with the next `noteOff` of the same channel and note (plan 3.8); a note-on without one gives no
 * note (`missing_note_off` is the MIDI family's). Times are relative to the action's cursor time (DS4, SC-005 (4)).
 */
function pairNotes(
  events: readonly MidiEvent[], atMs: number, releaseMs: number, pathOf: (k: number) => string, out: ResolvedNote[],
): void {
  events.forEach((e, k) => {
    if (e.type !== 'noteOn' || e.note === undefined) return;
    const channel = e.channel ?? 0;
    const noteOff = events
      .slice(k + 1)
      .find((o) => o.type === 'noteOff' && (o.channel ?? 0) === channel && o.note === e.note);
    if (noteOff === undefined) return;
    const offMs = atMs + noteOff.timeMs;
    out.push({ path: pathOf(k), channel, note: e.note, onMs: atMs + e.timeMs, offMs, soundsUntilMs: offMs + releaseMs });
  });
}

/** The `action` member the outline keeps: only `midi` and `presentation` have one. */
function actionOf(a: DemoFileAction): string | undefined {
  return a.type === 'midi' || a.type === 'presentation' ? a.action : undefined;
}

/**
 * DS4's walk: the cursor starts at 0 and only `wait` advances it. DS6's known start values: the snapshot defaults,
 * cleared by the entry preset, a `load_preset` and an instant set of a non-automatable parameter; a set, a ramp's
 * target and a sweep's rest value make a value known. A parameter the catalog lacks neither clears nor gets a known
 * value, and an unknown pattern gives no notes: their findings are the rule families'. `clears` lists the clearing
 * actions (the entry is applied before capture, so it is on no timeline); `span` counts them in file order, a
 * non-automatable set opening its own span (PD6).
 */
export function resolveSegment(
  segment: DemoFileSegment, index: number, catalog: CatalogIndex, release: ReleaseModel,
): ResolvedSegment {
  const known = new Map<string, number>();
  for (const [id, p] of catalog.parameters) known.set(id, p.defaultNormalizedValue);

  /** An instant set: true when it cleared every known value (DS6). */
  const instantSet = (parameterId: string, value: number): boolean => {
    const p = catalog.parameters.get(parameterId);
    if (p === undefined) return false;
    const clears = !p.isAutomatable;
    if (clears) known.clear();
    known.set(parameterId, value);
    return clears;
  };
  const rest = (parameterId: string, value: number): void => {
    if (catalog.parameters.has(parameterId)) known.set(parameterId, value);
  };

  if (segment.entry?.presetId !== undefined) known.clear();
  for (const p of segment.entry?.parameters ?? []) instantSet(p.parameterId, p.value);

  const actions: ResolvedAction[] = [];
  const transitions: ResolvedTransition[] = [];
  const notes: ResolvedNote[] = [];
  const markers: { path: string; marker: string; atMs: number }[] = [];
  const clears: { path: string; atMs: number; kind: 'load_preset' | 'non_automatable_set' }[] = [];
  let cursor = 0;
  let span = 0;

  segment.actions.forEach((a, j) => {
    const path = pointer('segments', index, 'actions', j);
    const atMs = cursor;
    let endMs: number | undefined;
    switch (a.type) {
      case 'wait':
        cursor += a.durationMs;
        break;
      case 'set_parameter':
        if (a.rampDurationMs === undefined) {
          const p = catalog.parameters.get(a.parameterId);
          if (p !== undefined && !p.isAutomatable) {
            span++;
            clears.push({ path, atMs, kind: 'non_automatable_set' });
          }
          instantSet(a.parameterId, a.value);
          transitions.push({
            path, parameterId: a.parameterId, kind: 'immediate', startMs: atMs, endMs: atMs, value: a.value,
            fromAtRunTime: false, restsAt: a.value, span,
          });
        } else {
          endMs = atMs + a.rampDurationMs;
          const from = known.get(a.parameterId);
          transitions.push({
            path, parameterId: a.parameterId, kind: 'ramp', startMs: atMs, endMs, to: a.value,
            ...(from === undefined ? {} : { from }), fromAtRunTime: from === undefined, restsAt: a.value, span,
          });
          rest(a.parameterId, a.value);
        }
        break;
      case 'sweep_parameter': {
        endMs = atMs + a.durationMs;
        const restsAt = a.halfCycles % 2 === 1 ? a.to : a.from; // src/host/transitions.ts:162
        transitions.push({
          path, parameterId: a.parameterId, kind: 'sweep', startMs: atMs, endMs, from: a.from, to: a.to,
          halfCycles: a.halfCycles, fromAtRunTime: false, restsAt, span,
        });
        rest(a.parameterId, restsAt);
        break;
      }
      case 'midi':
        switch (a.action) {
          case 'play_note':
          case 'play_chord': {
            endMs = atMs + a.durationMs;
            const channel = a.channel ?? 0;
            for (const n of a.action === 'play_note' ? [a.note] : a.notes) {
              notes.push({ path, channel, note: n, onMs: atMs, offMs: endMs, soundsUntilMs: endMs + release.releaseMs });
            }
            break;
          }
          case 'play_events': {
            const last = a.events[a.events.length - 1];
            if (last !== undefined) endMs = atMs + last.timeMs;
            pairNotes(a.events, atMs, release.releaseMs, (k) => pointer('segments', index, 'actions', j, 'events', k), notes);
            break;
          }
          case 'play_pattern': {
            const pattern = catalog.patterns.get(a.patternId);
            if (pattern === undefined) break;
            endMs = atMs + pattern.durationMs;
            pairNotes(pattern.events, atMs, release.releaseMs, () => path, notes);
            break;
          }
        }
        break;
      case 'load_preset':
        span++;
        known.clear();
        clears.push({ path, atMs, kind: 'load_preset' });
        break;
      case 'capture_marker':
        markers.push({ path, marker: a.marker, atMs });
        break;
      case 'select_page':
      case 'presentation':
        break;
    }
    const action = actionOf(a);
    actions.push({
      path, index: j, type: a.type, ...(action === undefined ? {} : { action }), atMs,
      ...(endMs === undefined ? {} : { endMs }), timingClass: TIMING_CLASS(a),
    });
  });

  // DS10 with PD7's intervals: no note sounding, no transition running, no must-complete action settling.
  const settling = actions.filter((x) => x.timingClass === 'must_complete');
  const holdable = (t: number): boolean =>
    !notes.some((n) => n.onMs <= t && t < n.soundsUntilMs) &&
    !transitions.some((x) => x.startMs <= t && t < x.endMs) &&
    !settling.some((x) => x.atMs <= t && t < x.atMs + LIMITS.settleMs);

  return {
    index, id: segment.id, startTimeMs: segment.startTimeMs, durationMs: cursor, actions, transitions, notes,
    markers: markers.map((m) => ({ ...m, holdable: holdable(m.atMs) })), clears,
    entry: {
      ...(segment.entry?.presetId === undefined ? {} : { presetId: segment.entry.presetId }),
      parameters: (segment.entry?.parameters ?? []).map((p) => ({ parameterId: p.parameterId, value: p.value })),
    },
  };
}

/** A ramp or sweep: an instant set runs over no interval. */
const isRunning = (t: ResolvedTransition): boolean => t.kind !== 'immediate';

/**
 * The timeline rules of one resolved segment (plan 3.8, PD7, PD8). Every finding's path is the action that triggers it
 * (the later action of a pair; the clearing action; the action whose effect overruns; the second marker's `/marker`;
 * a `play_events` note's event), and its `value` is the member there in `source`. One finding per rule and path.
 */
export function timelineFindings(segment: ResolvedSegment, source: DemoFileSegment): readonly Finding[] {
  const prefix = pointer('segments', segment.index);
  const out: Finding[] = [];
  const emitted = new Set<string>();
  const emit = (
    rule: RuleId, path: string, allowed: Allowed, message: string, phase?: 'semantic',
  ): void => {
    const key = `${rule} ${path}`;
    if (emitted.has(key)) return;
    emitted.add(key);
    const value = resolvePointer(source, path.slice(prefix.length)).value;
    out.push(finding(rule, path, { value, allowed, message, ...(phase === undefined ? {} : { phase }) }));
  };
  const end = segment.durationMs;
  const ms = (n: number): string => `${String(n)} ms`;

  // contradictory_parameter: two ramps or sweeps of one parameter overlap, or an instant set falls inside one (a set
  // at a ramp's start counts only when it comes after the ramp in file order).
  segment.transitions.forEach((later, j) => {
    const earlier = segment.transitions.slice(0, j).find((e) => {
      if (e.parameterId !== later.parameterId || !isRunning(e)) return false;
      if (isRunning(later)) return e.startMs < later.endMs && later.startMs < e.endMs;
      return (e.startMs < later.startMs && later.startMs < e.endMs) || later.startMs === e.startMs;
    });
    if (earlier === undefined) return;
    emit('contradictory_parameter', later.path,
      { description: `no other change of ${later.parameterId} from ${ms(earlier.startMs)} to ${ms(earlier.endMs)}` },
      `the ${later.kind} of ${later.parameterId} at ${ms(later.startMs)} overlaps the ${earlier.kind} at ${earlier.path}, `
        + `which runs from ${ms(earlier.startMs)} to ${ms(earlier.endMs)}`);
  });

  // transition_crosses_state_change: a ramp or sweep still running at a clearing action; one that starts at the
  // clear's cursor after it in file order is DS6's run-time ramp.
  for (const clear of segment.clears) {
    const crossing = segment.transitions.find((t) => isRunning(t) && t.endMs > clear.atMs && (
      t.startMs < clear.atMs || (t.startMs === clear.atMs && comparePointers(t.path, clear.path) < 0)));
    if (crossing === undefined) continue;
    const what = clear.kind === 'load_preset' ? 'the preset load' : 'the instant set of a non-automatable parameter';
    emit('transition_crosses_state_change', clear.path,
      { description: `no ramp or sweep running at ${ms(clear.atMs)}` },
      `${what} at ${ms(clear.atMs)} happens while the ${crossing.kind} of ${crossing.parameterId} at ${crossing.path} `
        + `runs from ${ms(crossing.startMs)} to ${ms(crossing.endMs)}`);
  }

  for (const t of segment.transitions) {
    if (t.endMs <= end) continue;
    emit('transition_past_segment_end', t.path, { description: `ends at or before the segment's end, ${ms(end)}` },
      `the ${t.kind} of ${t.parameterId} ends at ${ms(t.endMs)}, after the segment's end at ${ms(end)}`);
  }

  // settle_too_short (DS8): the first later fixed-time or must-complete action of a must-complete action.
  segment.actions.forEach((a, k) => {
    if (a.timingClass !== 'must_complete') return;
    const next = segment.actions.slice(k + 1).find((x) => x.timingClass === 'fixed' || x.timingClass === 'must_complete');
    if (next === undefined || next.atMs >= a.atMs + LIMITS.settleMs) return;
    emit('settle_too_short', next.path,
      { description: `at or after ${ms(a.atMs + LIMITS.settleMs)}: the ${a.type} at ${a.path} plus settleMs` },
      `the ${next.type} at ${ms(next.atMs)} comes ${ms(next.atMs - a.atMs)} after the must-complete ${a.type} at `
        + `${a.path}; it needs ${ms(LIMITS.settleMs)}`);
  });

  // duplicate_marker and PD8's marker count.
  const firstOf = new Map<string, string>();
  segment.markers.forEach((m, k) => {
    const first = firstOf.get(m.marker);
    if (first === undefined) firstOf.set(m.marker, m.path);
    else {
      emit('duplicate_marker', `${m.path}/marker`, { description: 'a marker ID not used earlier in this segment' },
        `the marker ${m.marker} is already used by ${first}`);
    }
    if (k === LIMITS.markersPerSegmentMax) {
      emit('schema_violation', m.path, { min: 0, max: LIMITS.markersPerSegmentMax },
        `segment ${segment.id} has more than ${String(LIMITS.markersPerSegmentMax)} capture markers`, 'semantic');
    }
  });

  segment.notes.forEach((n, j) => {
    // note_retriggered: an earlier note of the same channel and note with on <= t < off (t === off is allowed).
    const held = segment.notes.slice(0, j).find(
      (e) => e.channel === n.channel && e.note === n.note && e.onMs <= n.onMs && n.onMs < e.offMs);
    if (held !== undefined) {
      emit('note_retriggered', n.path, { description: `a note-on at or after ${ms(held.offMs)}, the note-off of ${held.path}` },
        `channel ${String(n.channel)} note ${String(n.note)} starts at ${ms(n.onMs)} while ${held.path} holds it until `
          + ms(held.offMs));
    }
    if (n.offMs > end) {
      emit('note_past_segment_end', n.path, { description: `a note-off at or before the segment's end, ${ms(end)}` },
        `channel ${String(n.channel)} note ${String(n.note)} ends at ${ms(n.offMs)}, after the segment's end at ${ms(end)}`);
    }
    if (n.soundsUntilMs > end) {
      emit('segment_not_ended', n.path,
        { description: `a note-off plus its release (${ms(n.soundsUntilMs - n.offMs)}) at or before ${ms(end)}` },
        `channel ${String(n.channel)} note ${String(n.note)} sounds until ${ms(n.soundsUntilMs)} (note-off plus release), `
          + `after the segment's end at ${ms(end)}`);
    }
  });

  return out;
}
