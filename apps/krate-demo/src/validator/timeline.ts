// The one timeline resolver (specs/krate-demo-phase7/plan.md section 3.8, PD5, PD6, PD7, PD8; spec DS4 to DS11): a
// structurally valid segment resolved once (cursor, transitions, notes, markers, clears), read by the semantic and
// quality phases, the report's outline and the compiler, so none of them can disagree about a time. Controllers and the
// pedal: specs/krate-demo-phase25/plan.md sections 3.11 and 3.12, calculated in controllers.ts. The narration wait, a
// `wait` with `untilNarrationEnds`: specs/krate-demo-phase22/plan.md section 3.2.

import type { ControllerType, MidiEvent } from '../host/midi.ts';
import type { CatalogIndex } from './catalog.ts';
import { controllerFacts, pedalTargets, resolveControllers, soundsUntil } from './controllers.ts';
import type { ControllerClear, ControllerMovement, PedalTarget, ResolvedController } from './controllers.ts';
import { finding } from './findings.ts';
import type { Allowed, Finding } from './findings.ts';
import type { PluginFacts, RunConfiguration } from './host-profile.ts';
import { LIMITS } from './limits.ts';
import { comparePointers, pointer, resolvePointer } from './pointer.ts';
import type { RuleId } from './rules.ts';
import { TIMING_CLASS } from './types.ts';
import type { ActionType, DemoFileAction, DemoFileSegment, TimingClass } from './types.ts';

export type { ResolvedController } from './controllers.ts';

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
  readonly onMs: number; readonly offMs: number;
  readonly soundsUntilMs: number;                      // offMs + release; later when a pedal holds the note (phase 25 FR-038)
}
export interface ResolvedAction {
  readonly path: string; readonly index: number; readonly type: ActionType; readonly action?: string;
  readonly atMs: number; readonly endMs?: number; readonly timingClass: TimingClass | null;
  readonly untilNarrationEnds?: true;                  // a narration wait; written only when the file has it
}
export interface ResolvedMarker { readonly path: string; readonly marker: string; readonly atMs: number; readonly holdable: boolean }
export interface ResolvedSegment {
  readonly index: number; readonly id: string; readonly startTimeMs: number; readonly durationMs: number;
  readonly actions: readonly ResolvedAction[]; readonly transitions: readonly ResolvedTransition[];
  readonly notes: readonly ResolvedNote[]; readonly markers: readonly ResolvedMarker[];
  readonly controllers: readonly ResolvedController[];   // time order, then file order
  readonly clears: readonly { readonly path: string; readonly atMs: number;
    readonly kind: 'load_preset' | 'non_automatable_set' | 'program_change' }[];
  readonly entry: { readonly presetId?: string; readonly parameters: readonly { readonly parameterId: string; readonly value: number }[] };
}

/** What `timelineFindings` needs beside a segment's members: which pedal is down when, and the release. */
const SOUNDING_OF = new WeakMap<ResolvedSegment, { readonly pedals: readonly PedalTarget[]; readonly releaseMs: number }>();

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

/** The first narration wait of the segment, with its planned end; it alone decides (krate-demo-phase22 FR-013). */
export function narrationWaitOf(
  resolved: ResolvedSegment,
): { readonly actionIndex: number; readonly endMs: number } | undefined {
  const first = resolved.actions.find((a) => a.untilNarrationEnds === true);
  return first === undefined ? undefined : { actionIndex: first.index, endMs: waitEndMs(resolved, first.index) };
}

/** Whether a note of a later action follows any narration wait of the segment (krate-demo-phase22 FR-008, FR-019). */
export function hasUsedNarrationWait(resolved: ResolvedSegment): boolean {
  const first = narrationWaitOf(resolved);
  return first !== undefined && resolved.notes.some((n) => actionIndexOf(n.path) > first.actionIndex);
}

/** The index of the action a path lies in: `/segments/<i>/actions/<j>`, or a member below it (a note's event). */
function actionIndexOf(path: string): number {
  return Number(path.split('/')[4]);
}

/** Whether `settleMs` follow the action: it is must-complete, or a `program_change` (phase 25 FR-039). */
const settles = (a: ResolvedAction): boolean => a.timingClass === 'must_complete' || a.action === 'program_change';

/**
 * The path of the first note, transition, controller movement or settling action in file order that belongs to an action
 * before `actionIndex` and runs at `t`: `holdable`'s intervals (`resolveSegment`), without the actions that start right
 * after the wait, because a hold moves those (DS6).
 */
function firstRunningBefore(resolved: ResolvedSegment, actionIndex: number, t: number): string | undefined {
  return [
    ...resolved.notes.filter((n) => n.onMs <= t && t < n.soundsUntilMs),
    ...resolved.transitions.filter((x) => x.startMs <= t && t < x.endMs),
    ...resolved.controllers.filter((x) => x.startMs <= t && t < x.endMs),
    ...resolved.actions.filter((x) => settles(x) && x.atMs <= t && t < x.atMs + LIMITS.settleMs),
  ].map((x) => x.path).filter((path) => actionIndexOf(path) < actionIndex).sort(comparePointers)[0];
}

const quietBefore = (resolved: ResolvedSegment, actionIndex: number, t: number): boolean =>
  firstRunningBefore(resolved, actionIndex, t) === undefined;

/**
 * Where time may be added while recording, in time order, one entry per moment (specs/krate-demo-phase14/plan.md
 * section 3.2; spec DS6): the end of each quiet wait, each holdable marker and the segment's end. Points at one moment
 * count once, as the end, else the first marker, else the wait. The first narration wait keeps its own point: no marker
 * takes its place, and when actions follow it at the segment's last moment, the end is a second point there, because a
 * hold at the end would not move them (specs/krate-demo-phase22/plan.md PD5).
 */
export function liveHoldPoints(resolved: ResolvedSegment): readonly HoldPoint[] {
  const markers = new Map(resolved.markers.map((m) => [m.path, m]));
  const own = narrationWaitOf(resolved)?.actionIndex;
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
    if (m?.holdable !== true) continue;
    const there = points.get(m.atMs);
    if (there === undefined || (there.marker === null && there.actionIndex !== own)) {
      points.set(m.atMs, { actionIndex: a.index, marker: m.marker, atMs: m.atMs });
    }
  }
  const end: HoldPoint = { actionIndex: null, marker: null, atMs: resolved.durationMs };
  const last = points.get(end.atMs)?.actionIndex;
  if (last !== undefined && last === own && last < resolved.actions.length - 1) return [...points.values(), end];
  points.set(end.atMs, end);
  return [...points.values()];
}

/** A note before the pedal is known. */
type PlayedNote = Omit<ResolvedNote, 'soundsUntilMs'>;

/**
 * Pairs each `noteOn` with the next `noteOff` of the same channel and note (plan 3.8); a note-on without one gives no
 * note (`missing_note_off` is the MIDI family's). Times are relative to the action's cursor time (DS4, SC-005 (4)).
 */
function pairNotes(
  events: readonly MidiEvent[], atMs: number, pathOf: (k: number) => string, out: PlayedNote[],
): void {
  events.forEach((e, k) => {
    if (e.type !== 'noteOn' || e.note === undefined) return;
    const channel = e.channel ?? 0;
    const noteOff = events
      .slice(k + 1)
      .find((o) => o.type === 'noteOff' && (o.channel ?? 0) === channel && o.note === e.note);
    if (noteOff === undefined) return;
    out.push({ path: pathOf(k), channel, note: e.note, onMs: atMs + e.timeMs, offMs: atMs + noteOff.timeMs });
  });
}

export type ControllerAction = Extract<DemoFileAction, {
  readonly action: 'pitch_bend' | 'mod_wheel' | 'aftertouch' | 'control_change' | 'sustain_pedal' }>;
/** A controller and the number it goes to. */
export interface Control { readonly type: ControllerType; readonly controller?: number | undefined; readonly to: number }

/** Phase 25 FR-017: the wheel is controller 1, the pedal controller 64 with 127 for down and 0 for up. */
export function controlOf(a: ControllerAction): Control {
  switch (a.action) {
    case 'pitch_bend': return { type: 'pitchBend', to: a.value };
    case 'mod_wheel': return { type: 'controlChange', controller: 1, to: a.value };
    case 'aftertouch': return { type: 'channelPressure', to: a.value };
    case 'control_change': return { type: 'controlChange', controller: a.controller, to: a.value };
    case 'sustain_pedal': return { type: 'controlChange', controller: 64, to: a.down ? 127 : 0 };
  }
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
 * non-automatable set opening its own span (PD6). A `program_change` clears like a `load_preset` (phase 25 FR-037). A
 * controller the plugin does not listen to, or one that moves a catalog parameter, gives no movement: its finding is
 * `midi_control_unavailable`.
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
  const played: PlayedNote[] = [];
  const movements: ControllerMovement[] = [];
  const markers: { path: string; marker: string; atMs: number }[] = [];
  const clears: ResolvedSegment['clears'][number][] = [];
  let cursor = 0;
  let span = 0;

  const move = (
    control: Control, channel: number, place: Omit<ControllerMovement, 'channel' | 'to' | 'entry'>,
  ): void => {
    const entry = catalog.midi.controllerAt(control.type, control.controller, channel);
    if (entry === undefined || entry.parameterId !== undefined) return;
    movements.push({ ...place, channel, to: control.to, entry });
  };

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
              played.push({ path, channel, note: n, onMs: atMs, offMs: endMs });
            }
            break;
          }
          case 'play_events': {
            const last = a.events[a.events.length - 1];
            if (last !== undefined) endMs = atMs + last.timeMs;
            const eventPath = (k: number): string => pointer('segments', index, 'actions', j, 'events', k);
            pairNotes(a.events, atMs, eventPath, played);
            a.events.forEach((e, k) => {
              if ((e.type !== 'controlChange' && e.type !== 'pitchBend') || e.value === undefined) return;
              const eventMs = atMs + e.timeMs;
              move({ type: e.type, controller: e.type === 'controlChange' ? e.controller : undefined, to: e.value },
                e.channel ?? 0, { path: eventPath(k), actionIndex: j, eventIndex: k, startMs: eventMs, endMs: eventMs });
            });
            break;
          }
          case 'play_pattern': {
            const pattern = catalog.patterns.get(a.patternId);
            if (pattern === undefined) break;
            endMs = atMs + pattern.durationMs;
            pairNotes(pattern.events, atMs, () => path, played);
            break;
          }
          case 'pitch_bend':
          case 'mod_wheel':
          case 'aftertouch':
          case 'control_change':
          case 'sustain_pedal':
            if (a.action !== 'sustain_pedal' && a.rampDurationMs !== undefined) endMs = atMs + a.rampDurationMs;
            move(controlOf(a), a.channel ?? 0, { path, actionIndex: j, eventIndex: -1, startMs: atMs, endMs: endMs ?? atMs });
            break;
          case 'program_change': {
            span++;
            known.clear();
            clears.push({ path, atMs, kind: 'program_change' });
            const programs = catalog.midi.programsAt(a.channel ?? 0);
            if (programs?.parameterId !== undefined) {
              rest(programs.parameterId, programs.count > 1 ? a.program / (programs.count - 1) : 0);
            }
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
      ...(a.type === 'wait' && a.untilNarrationEnds === true ? { untilNarrationEnds: true } : {}),
    });
  });

  // A set of a non-automatable parameter does not move a controller.
  const controllers = resolveControllers(movements, controllerClears(clears.filter((c) => c.kind !== 'non_automatable_set')));
  const pedals = pedalTargets(controllers, catalog.midi);
  const notes: readonly ResolvedNote[] = played.map((n) =>
    ({ ...n, soundsUntilMs: soundsUntil(n.offMs, n.channel, release.releaseMs, cursor, pedals) }));

  // DS10 with PD7's intervals: no note sounding, no transition or controller ramp running, no action settling.
  const settling = actions.filter(settles);
  const holdable = (t: number): boolean =>
    !notes.some((n) => n.onMs <= t && t < n.soundsUntilMs) &&
    !transitions.some((x) => x.startMs <= t && t < x.endMs) &&
    !controllers.some((x) => x.startMs <= t && t < x.endMs) &&
    !settling.some((x) => x.atMs <= t && t < x.atMs + LIMITS.settleMs);

  const resolved: ResolvedSegment = {
    index, id: segment.id, startTimeMs: segment.startTimeMs, durationMs: cursor, actions, transitions, notes, controllers,
    markers: markers.map((m) => ({ ...m, holdable: holdable(m.atMs) })), clears,
    entry: {
      ...(segment.entry?.presetId === undefined ? {} : { presetId: segment.entry.presetId }),
      parameters: (segment.entry?.parameters ?? []).map((p) => ({ parameterId: p.parameterId, value: p.value })),
    },
  };
  SOUNDING_OF.set(resolved, { pedals, releaseMs: release.releaseMs });
  return resolved;
}

/** The clears as controllers.ts reads them. */
function controllerClears(clears: ResolvedSegment['clears']): readonly ControllerClear[] {
  return clears.map((c) => ({ path: c.path, actionIndex: actionIndexOf(c.path), atMs: c.atMs }));
}

/** A ramp or sweep: an instant set runs over no interval. */
const isRunning = (t: ResolvedTransition): boolean => t.kind !== 'immediate';

const ms = (n: number): string => `${String(n)} ms`;

/** One finding of `timelineFindings`; `own` holds what differs from the registry's row. */
type Emit = (
  rule: RuleId, path: string, allowed: Allowed, message: string,
  own?: { readonly phase?: 'semantic'; readonly fixHint?: string },
) => void;

const CLEAR_TEXT: Readonly<Record<ResolvedSegment['clears'][number]['kind'], string>> = {
  load_preset: 'the preset load',
  non_automatable_set: 'the instant set of a non-automatable parameter',
  program_change: 'the program change',
};

const controllerText = (c: ResolvedController): string => `${c.name} on channel ${String(c.channel)}`;
const movementText = (c: ResolvedController): string => c.endMs > c.startMs
  ? `the ramp of ${controllerText(c)} from ${ms(c.startMs)} to ${ms(c.endMs)}`
  : `the movement of ${controllerText(c)} at ${ms(c.startMs)}`;

/** The controller facts of a segment as findings (specs/krate-demo-phase25/plan.md section 3.12, PD12). */
function controllerRules(segment: ResolvedSegment, pedals: readonly PedalTarget[], emit: Emit): void {
  const end = ms(segment.durationMs);
  const clearAt = new Map(segment.clears.map((c) => [c.path, c]));
  for (const f of controllerFacts(segment.controllers, pedals, controllerClears(segment.clears), segment.durationMs)) {
    const c = f.controller;
    const clear = clearAt.get(f.path);
    switch (f.kind) {
      case 'pedal_down_at_end':
        emit('pedal_not_released', f.path, { description: `${c.name} lifted at or before the segment's end, ${end}` },
          `${controllerText(c)} goes down at ${ms(c.startMs)} and is still down at the segment's end at ${end}`);
        break;
      case 'away_at_end':
        emit('controller_not_returned', f.path, { values: [c.defaultNumber] },
          `${controllerText(c)} rests at ${String(c.to)} after its last movement at ${ms(c.endMs)}; its default is `
            + String(c.defaultNumber));
        break;
      case 'past_end':
        emit('transition_past_segment_end', f.path, { description: `ends at or before the segment's end, ${end}` },
          `${movementText(c)} goes past the segment's end at ${end}`,
          { fixHint: 'Move the controller earlier or shorten its ramp, or add a `wait` so the segment lasts until the movement ends.' });
        break;
      case 'overlap':
        if (f.other === undefined) break;
        emit('contradictory_parameter', f.path,
          { description: f.other.endMs > f.other.startMs
            ? `no other movement of ${f.other.name} from ${ms(f.other.startMs)} to ${ms(f.other.endMs)}`
            : `no ramp of ${c.name} running at ${ms(f.other.startMs)}` },
          `${movementText(c)} overlaps ${movementText(f.other)}, at ${f.other.path}`,
          { fixHint: 'Let the ramp of the controller end first (add a `wait`), or drop one of the two movements.' });
        break;
      case 'ramp_at_clear':
        if (clear === undefined) break;
        emit('transition_crosses_state_change', f.path, { description: `no ramp of a controller running at ${ms(clear.atMs)}` },
          `${CLEAR_TEXT[clear.kind]} at ${ms(clear.atMs)} happens during ${movementText(c)}, at ${c.path}`,
          { fixHint: 'Add a `wait` so the ramp of the controller ends first.' });
        break;
      case 'away_at_clear':
        // FR-036: a set of a non-automatable parameter does not ask for controllers at rest.
        if (clear === undefined || clear.kind === 'non_automatable_set') break;
        emit('transition_crosses_state_change', f.path,
          { description: `${c.name} at its default, ${String(c.defaultNumber)}, at ${ms(clear.atMs)}` },
          `${CLEAR_TEXT[clear.kind]} at ${ms(clear.atMs)} happens while ${controllerText(c)} is at ${String(c.to)}, set at `
            + `${c.path}; its default is ${String(c.defaultNumber)}`,
          { fixHint: 'Move the controller back to its default, or lift the pedal, before the preset load or the program change.' });
        break;
    }
  }
}

/** `settle_too_short` on both sides of each `program_change` (phase 25 FR-036, DS12); the path is the later of the two. */
function programSettling(segment: ResolvedSegment, emit: Emit): void {
  for (const p of segment.actions.filter((a) => a.action === 'program_change')) {
    const earliestMs = p.atMs + LIMITS.settleMs;
    const after = (path: string, atMs: number, what: string, fixHint: string): void => {
      if (atMs >= earliestMs) return;
      emit('settle_too_short', path, { description: `at or after ${ms(earliestMs)}: the program_change at ${p.path} plus settleMs` },
        `${what} comes ${ms(atMs - p.atMs)} after the program_change at ${p.path}; it needs ${ms(LIMITS.settleMs)}`, { fixHint });
    };
    const action = segment.actions.slice(p.index + 1).find((x) => x.timingClass === 'fixed' || x.timingClass === 'must_complete');
    if (action !== undefined) {
      after(action.path, action.atMs,
        `the ${action.action === undefined ? action.type : `${action.type} ${action.action}`} at ${ms(action.atMs)}`,
        'Put a `wait` of at least `settleMs` after the `program_change`.');
    }
    // `controllers` is in time order, so this also finds an event of a `play_events` that began before the program.
    const isBefore = (atMs: number, path: string): boolean =>
      atMs < p.atMs || (atMs === p.atMs && comparePointers(path, p.path) < 0);
    const movement = segment.controllers.find((c) => !isBefore(c.startMs, c.path));
    if (movement !== undefined) {
      after(movement.path, movement.startMs, movementText(movement), 'Move the controller at least `settleMs` after the `program_change`.');
    }

    const last = [
      ...segment.transitions.map((t) => ({ path: t.path, endMs: t.endMs, what: `the ${t.kind} of ${t.parameterId}` })),
      ...segment.controllers.map((c) => ({ path: c.path, endMs: c.endMs, what: movementText(c) })),
    ].filter((x) => isBefore(x.endMs, x.path)).sort((a, b) => a.endMs - b.endMs || comparePointers(a.path, b.path)).at(-1);
    if (last === undefined || p.atMs >= last.endMs + LIMITS.settleMs) continue;
    emit('settle_too_short', p.path,
      { description: `at or after ${ms(last.endMs + LIMITS.settleMs)}: the end of the change at ${last.path} plus settleMs` },
      `the program_change at ${ms(p.atMs)} comes ${ms(p.atMs - last.endMs)} after the end of ${last.what}, at ${last.path}; `
        + `it needs ${ms(LIMITS.settleMs)}`,
      { fixHint: 'Put a `wait` of at least `settleMs` between the last change and the `program_change`.' });
  }
}

/**
 * The timeline rules of one resolved segment (plan 3.8, PD7, PD8). Every finding's path is the action that triggers it
 * (the later action of a pair; the clearing action; the action whose effect overruns; the second marker's `/marker`;
 * the event of a `play_events`), and its `value` is the member there in `source`. One finding per rule and path.
 * `segment` is a result of `resolveSegment`.
 */
export function timelineFindings(segment: ResolvedSegment, source: DemoFileSegment): readonly Finding[] {
  const sounding = SOUNDING_OF.get(segment);
  if (sounding === undefined) throw new Error(`segment ${segment.id} is not a result of resolveSegment`);
  const prefix = pointer('segments', segment.index);
  const out: Finding[] = [];
  const emitted = new Set<string>();
  const emit: Emit = (rule, path, allowed, message, own) => {
    const key = `${rule} ${path}`;
    if (emitted.has(key)) return;
    emitted.add(key);
    const value = resolvePointer(source, path.slice(prefix.length)).value;
    out.push(finding(rule, path, { value, allowed, message, ...own }));
  };
  const end = segment.durationMs;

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
    emit('transition_crosses_state_change', clear.path,
      { description: `no ramp or sweep running at ${ms(clear.atMs)}` },
      `${CLEAR_TEXT[clear.kind]} at ${ms(clear.atMs)} happens while the ${crossing.kind} of ${crossing.parameterId} at ${crossing.path} `
        + `runs from ${ms(crossing.startMs)} to ${ms(crossing.endMs)}`,
      clear.kind === 'program_change' ? { fixHint: 'Add a `wait` so the transition ends before the program change.' } : undefined);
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

  controllerRules(segment, sounding.pedals, emit);
  programSettling(segment, emit);

  // narration_wait_not_quiet: every narration wait, not only the first (krate-demo-phase22 PD4).
  for (const a of segment.actions) {
    if (a.untilNarrationEnds !== true) continue;
    const waitEnd = waitEndMs(segment, a.index);
    const running = firstRunningBefore(segment, a.index, waitEnd);
    if (running === undefined) continue;
    emit('narration_wait_not_quiet', a.path,
      { description: `a wait at whose end, ${ms(waitEnd)}, nothing earlier still sounds, moves or settles` },
      `the wait until the narration ends is over at ${ms(waitEnd)}, but ${running} still sounds, moves or settles then`);
  }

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
        `segment ${segment.id} has more than ${String(LIMITS.markersPerSegmentMax)} capture markers`, { phase: 'semantic' });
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
    if (n.soundsUntilMs > end && n.soundsUntilMs > n.offMs + sounding.releaseMs) {
      emit('segment_not_ended', n.path,
        { description: `a pedal lift plus its release (${ms(sounding.releaseMs)}) at or before ${ms(end)}` },
        `channel ${String(n.channel)} note ${String(n.note)} is held by the pedal until ${ms(n.soundsUntilMs - sounding.releaseMs)} `
          + `and sounds until ${ms(n.soundsUntilMs)} (pedal lift plus release), after the segment's end at ${ms(end)}`,
        { fixHint: 'Lift the pedal earlier, or end the segment with a `wait` long enough for the release after the lift.' });
    } else if (n.soundsUntilMs > end) {
      emit('segment_not_ended', n.path,
        { description: `a note-off plus its release (${ms(n.soundsUntilMs - n.offMs)}) at or before ${ms(end)}` },
        `channel ${String(n.channel)} note ${String(n.note)} sounds until ${ms(n.soundsUntilMs)} (note-off plus release), `
          + `after the segment's end at ${ms(end)}`);
    }
  });

  return out;
}
