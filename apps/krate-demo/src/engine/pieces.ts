// Cutting a segment's schedule into pieces at each blocking live action, rebasing each piece on the `gridMs` grid,
// mapping its transitions to the upload summary, and the take's audible intervals (specs/krate-demo-phase10/spec.md
// DS4 step 5, DS9, FR-024, FR-074; plan section 3.7, PD1, PD2; tasks.md correction 14). Pure: every item is a new
// object, the compiled (frozen) forms are only read. Signatures frozen by tasks.md T002; bodies are T013's.

import { expandMidi, isNoteEntry } from '../host/midi.ts';
import type { MidiForm } from '../host/midi.ts';
import { msToSamples } from '../host/transitions.ts';
import type { TransitionForm } from '../host/transitions.ts';
import type { ScheduleItem } from '../host/types.ts';
import type { CompiledMidi, CompiledSegment, CompiledTransition, LiveAction } from './compile.ts';
import type { StartValue } from './start-values.ts';

export interface Piece {
  readonly index: number;
  readonly afterLiveAction: string | null;        // the blocking live action's path this piece waits for (null for piece 0)
  readonly actionPaths: readonly string[];        // the actions whose items it carries, file order
  readonly baseMs: number;                        // B: 0 for piece 0
  readonly baseSamples: number;                   // B * sr / 1000, an exact integer
  readonly items: readonly ScheduleItem[];        // forms with atMs rebased by -B; every ramp has `from`
  readonly transitionPaths: readonly string[];    // one per transition the adapter will number, in upload order (PD2)
}

type ParameterForm = TransitionForm & { readonly kind: 'immediate' | 'ramp' | 'sweep' };

/**
 * The must-complete live actions, in file order: the schedule is cut at these and at no other (FR-044 and PD10 of
 * specs/krate-demo-phase12). A concurrent one (a highlight, its removal) runs beside the schedule and divides nothing.
 */
export function blockingActions(seg: CompiledSegment): readonly LiveAction[] {
  return seg.liveActions.filter((a) => a.timingClass === 'must_complete');
}

/** An action's pointer, canonical indices only (as src/engine/failure.ts:20). */
const ACTION_PATH = /^\/segments\/(0|[1-9][0-9]*)\/actions\/(0|[1-9][0-9]*)$/;

function actionIndexOf(path: string): number {
  const m = ACTION_PATH.exec(path);
  if (m === null) throw new RangeError(`pieces: ${JSON.stringify(path)} is not an action path /segments/<i>/actions/<j>`);
  return Number(m[2]);
}

/** The transition's parameter forms: one, or a `together`'s members. Compiled forms carry no hold (compile.ts:56). */
function membersOf(t: CompiledTransition): readonly ParameterForm[] {
  if (t.kind === 'hold') throw new RangeError(`pieces: the hold at ${t.path} has no place in a compiled segment`);
  return t.kind === 'together' ? t.items : [t];
}

function earliestMs(t: CompiledTransition | CompiledMidi): number {
  if (t.kind === 'wait') throw new RangeError(`pieces: the MIDI wait at ${t.path} has no place in a compiled segment`);
  return 'atMs' in t ? t.atMs : Math.min(...membersOf(t).map((f) => f.atMs));
}

/** A parameter form moved by `-baseMs`; a ramp takes `from` (its run-time start, or its compiled one) or throws. */
function rebasedMember(f: ParameterForm, baseMs: number, from: number | undefined, path: string): ParameterForm {
  const atMs = f.atMs - baseMs;
  switch (f.kind) {
    case 'immediate':
      return { kind: 'immediate', parameter: f.parameter, value: f.value, atMs };
    case 'ramp': {
      const start = from ?? f.from;
      if (start === undefined) {
        throw new RangeError(`pieces: the ramp of ${f.parameter} at ${path} has no from; its run-time start was not resolved`);
      }
      return { kind: 'ramp', parameter: f.parameter, from: start, to: f.to, durationMs: f.durationMs, atMs };
    }
    case 'sweep':
      return { kind: 'sweep', parameter: f.parameter, from: f.from, to: f.to, durationMs: f.durationMs, halfCycles: f.halfCycles, atMs };
  }
}

function rebasedTransition(t: CompiledTransition, baseMs: number, from: number | undefined): TransitionForm {
  if (t.kind === 'hold') throw new RangeError(`pieces: the hold at ${t.path} has no place in a compiled segment`);
  if (t.kind === 'together') {
    return { kind: 'together', items: t.items.map((f) => rebasedMember(f, baseMs, undefined, t.path)) };
  }
  return rebasedMember(t, baseMs, from, t.path);
}

function rebasedMidi(m: CompiledMidi, baseMs: number): MidiForm {
  switch (m.kind) {
    case 'note':
      return { kind: 'note', atMs: m.atMs - baseMs, note: m.note, velocity: m.velocity, durationMs: m.durationMs,
        ...(m.channel === undefined ? {} : { channel: m.channel }) };
    case 'chord':
      return { kind: 'chord', atMs: m.atMs - baseMs, notes: [...m.notes], velocity: m.velocity, durationMs: m.durationMs,
        ...(m.channel === undefined ? {} : { channel: m.channel }) };
    case 'sequence':
      return { kind: 'sequence', atMs: m.atMs - baseMs, steps: [...m.steps] };
    case 'control':
      return { kind: 'control', atMs: m.atMs - baseMs, type: m.type, value: m.value,
        ...(m.controller === undefined ? {} : { controller: m.controller }),
        ...(m.channel === undefined ? {} : { channel: m.channel }),
        ...(m.ramp === undefined ? {} : { ramp: { ...m.ramp } }) };
    case 'program':
      return { kind: 'program', atMs: m.atMs - baseMs, program: m.program,
        ...(m.channel === undefined ? {} : { channel: m.channel }) };
    case 'wait':
      throw new RangeError(`pieces: the MIDI wait at ${m.path} has no place in a compiled segment`);
  }
}

/** The run-time start of each `fromAtRunTime` ramp by transition index; any other target is an engine defect. */
function startsByTransition(seg: CompiledSegment, starts: readonly StartValue[]): ReadonlyMap<number, number> {
  const out = new Map<number, number>();
  for (const s of starts) {
    const t = seg.transitions[s.transitionIndex];
    if (t?.kind !== 'ramp' || t.fromAtRunTime !== true || t.parameter !== s.parameter) {
      throw new RangeError(`pieces: start value ${String(s.transitionIndex)} (${s.parameter}) names no run-time ramp of segment ${seg.id}`);
    }
    out.set(s.transitionIndex, s.value);
  }
  return out;
}

/**
 * DS4 step 5: piece 0 holds the items of the actions before the first of `blockingActions`, piece k+1 those after
 * blocking action k and before blocking action k+1 (by action index `j`), an action's items staying in its piece.
 * Piece k ≥ 1 is rebased on `B`, the largest multiple of `gridMs(sampleRate)` at or below its earliest `atMs` (PD1),
 * so `atSample = contentStart + baseSamples` places every item on the sample one whole upload would. An empty later
 * piece takes `B` from the content end (it carries nothing, and the content end is the latest base that is still
 * inside the take). Items: transitions first, then MIDI, each in file order; `transitionPaths` lists one path per
 * transition the adapter numbers, a `together` member each (PD2). Throws `RangeError` when a ramp still lacks `from`,
 * so no upload needs a `param.get`.
 */
export function cutPieces(seg: CompiledSegment, starts: readonly StartValue[], sampleRate: number): readonly Piece[] {
  const grid = gridMs(sampleRate);
  const runTimeFrom = startsByTransition(seg, starts);
  const live = blockingActions(seg).map((a) => ({ path: a.path, j: actionIndexOf(a.path) }));
  const pieceOf = (path: string): number => {
    const j = actionIndexOf(path);
    const k = live.findIndex((l) => j < l.j);
    return k === -1 ? live.length : k;
  };

  const buckets = [...live, null].map(() => ({
    ts: [] as { readonly i: number; readonly t: CompiledTransition }[],
    ms: [] as CompiledMidi[],
  }));
  seg.transitions.forEach((t, i) => buckets[pieceOf(t.path)]?.ts.push({ i, t }));
  seg.midi.forEach((m) => buckets[pieceOf(m.path)]?.ms.push(m));

  return buckets.map(({ ts, ms }, k): Piece => {
    const earliest = Math.min(...ts.map(({ t }) => earliestMs(t)), ...ms.map(earliestMs));
    const baseMs = k === 0 ? 0 : Math.floor((Number.isFinite(earliest) ? earliest : seg.durationMs) / grid) * grid;
    const paths = new Set([...ts.map(({ t }) => t.path), ...ms.map((m) => m.path)]);
    return {
      index: k,
      afterLiveAction: k === 0 ? null : (live[k - 1]?.path ?? null),
      actionPaths: [...paths].sort((a, b) => actionIndexOf(a) - actionIndexOf(b)),
      baseMs,
      baseSamples: (baseMs * sampleRate) / 1000,
      items: [
        ...ts.map(({ i, t }) => rebasedTransition(t, baseMs, runTimeFrom.get(i))),
        ...ms.map((m) => rebasedMidi(m, baseMs)),
      ],
      transitionPaths: ts.flatMap(({ t }) => membersOf(t).map(() => t.path)),
    };
  });
}

function gcd(a: number, b: number): number {
  let [x, y] = [a, b];
  while (y !== 0) [x, y] = [y, x % y];
  return x;
}

/** `1000 / gcd(sampleRate, 1000)`. */
export function gridMs(sampleRate: number): number {
  if (!(Number.isInteger(sampleRate) && sampleRate > 0)) {
    throw new RangeError(`gridMs: a sample rate must be a positive whole number of Hz, got ${String(sampleRate)}`);
  }
  return 1000 / gcd(sampleRate, 1000);
}

/**
 * DS9, FR-074: per note-on of `seg.midi` (expanded with `expandMidi`, content-relative samples), `[on, min(off, on +
 * round(W·sr/1000)))`, where `off` is the next note-off of the same channel and note; clipped to `[0, the content's
 * length)`, zero-length intervals dropped, shifted by `contentStartSample`. Empty when `audibleWindowMs` is 0: the take
 * is then asked for one audible window per segment with a note instead (`TakeContent.soundExpected`, Phase 18 FR-024).
 */
export function audibleIntervals(seg: CompiledSegment, contentStartSample: number, sampleRate: number,
  audibleWindowMs: number): readonly { startSample: number; endSample: number }[] {
  if (audibleWindowMs === 0) return [];
  const window = msToSamples(audibleWindowMs, sampleRate);
  const length = msToSamples(seg.durationMs, sampleRate);
  // Without the controller forms: a ramp needs the block size, and only notes count (krate-demo-phase25 FR-050).
  const noteForms = seg.midi.filter((m) => m.kind !== 'control' && m.kind !== 'program');
  const notes = expandMidi(noteForms, { sampleRate }).filter(isNoteEntry);
  const out: { startSample: number; endSample: number }[] = [];
  notes.forEach((e, i) => {
    if (e.kind !== 'noteOn') return;
    const off = notes.slice(i + 1).find((o) => o.kind === 'noteOff' && o.channel === e.channel && o.note === e.note);
    const on = Number(e.sample);
    const start = Math.max(0, on);
    const end = Math.min(off === undefined ? length : Number(off.sample), on + window, length);
    if (end > start) out.push({ startSample: contentStartSample + start, endSample: contentStartSample + end });
  });
  return out;
}
