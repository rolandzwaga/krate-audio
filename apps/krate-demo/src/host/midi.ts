// MIDI forms to note, controller and program entries in samples (specs/krate-demo-phase5/plan.md section 3.21 `midi.ts`;
// FR-105, DS10; specs/krate-demo-phase25/plan.md section 3.7, FR-012). The cursor advances in milliseconds and each event
// is rounded once, so waits do not accumulate rounding error (T061).

import { HostAdapterError } from './errors.ts';
import type { WireControllerEntry, WireMidiEntry, WireNoteEntry } from './protocol.ts';
import { msToSamples, rampPoints } from './transitions.ts';

export interface MidiEvent {
  readonly timeMs: number;
  readonly type: 'noteOn' | 'noteOff' | 'controlChange' | 'pitchBend';
  readonly channel?: number;
  readonly note?: number;
  readonly velocity?: number;
  readonly controller?: number;
  readonly value?: number;
}

/** What a controller movement moves (specs/krate-demo-phase25/plan.md section 3.7). */
export type ControllerType = 'controlChange' | 'pitchBend' | 'channelPressure';

export type MidiForm =
  | { readonly kind: 'note'; readonly atMs: number; readonly note: number; readonly velocity: number; readonly durationMs: number; readonly channel?: number }
  | { readonly kind: 'chord'; readonly atMs: number; readonly notes: readonly number[]; readonly velocity: number; readonly durationMs: number; readonly channel?: number }
  | { readonly kind: 'sequence'; readonly atMs: number; readonly steps: readonly ({ readonly kind: 'event'; readonly event: MidiEvent } | { readonly kind: 'wait'; readonly durationMs: number })[] }
  | { readonly kind: 'wait'; readonly durationMs: number }
  | { readonly kind: 'control'; readonly atMs: number; readonly type: ControllerType; readonly controller?: number;
      readonly value: number; readonly channel?: number;
      readonly ramp?: { readonly from: number; readonly durationMs: number } }
  | { readonly kind: 'program'; readonly atMs: number; readonly program: number; readonly channel?: number };

export function isNoteEntry(e: WireMidiEntry): e is WireNoteEntry {
  return e.kind === 'noteOn' || e.kind === 'noteOff';
}

/** The largest value of each controller type; the smallest is 0. */
const VALUE_MAX: Readonly<Record<ControllerType, number>> = { controlChange: 127, pitchBend: 16383, channelPressure: 127 };

/** Where a value sits, for the error message and data: `form <i>` or `form <i> step <s>`. */
interface Site {
  readonly form: number;
  readonly step?: number;
}

function where(site: Site): string {
  return site.step === undefined ? `form ${String(site.form)}` : `form ${String(site.form)} step ${String(site.step)}`;
}

function inRange(value: number | undefined, min: number, max: number): value is number {
  return value !== undefined && Number.isInteger(value) && value >= min && value <= max;
}

/** DS10: refuses a value outside its range with `value_out_of_range`, naming the site. */
function checkRange(site: Site, field: string, value: number | undefined, min: number, max: number): number {
  if (!inRange(value, min, max)) {
    throw new HostAdapterError(
      'value_out_of_range',
      `${where(site)}: ${field} ${String(value)} is outside ${String(min)}..${String(max)} (DS10)`,
      { ...site, field, value, min, max },
    );
  }
  return value;
}

/** Rounds a millisecond time to its sample; called once per event. */
type ToSample = (ms: number) => number;

function expandNotes(
  site: Site,
  startMs: number,
  notes: readonly number[],
  velocity: number,
  durationMs: number,
  channel: number | undefined,
  toSample: ToSample,
  out: WireMidiEntry[],
): void {
  const ch = checkRange(site, 'channel', channel ?? 0, 0, 15);
  const vel = checkRange(site, 'velocity', velocity, 1, 127);
  const checked = notes.map((n) => checkRange(site, 'note', n, 0, 127));
  for (const note of checked) out.push({ sample: toSample(startMs), kind: 'noteOn', channel: ch, note, velocity: vel });
  for (const note of checked) out.push({ sample: toSample(startMs + durationMs), kind: 'noteOff', channel: ch, note });
}

/** One controller movement as an entry; a missing or out-of-range member is refused (FR-012). */
function controllerEntry(
  site: Site,
  move: { readonly type: ControllerType; readonly controller?: number; readonly value?: number; readonly channel?: number },
  sample: number,
): Exclude<WireControllerEntry, { kind: 'programChange' }> {
  const channel = checkRange(site, 'channel', move.channel ?? 0, 0, 15);
  const value = checkRange(site, 'value', move.value, 0, VALUE_MAX[move.type]);
  if (move.type !== 'controlChange') return { sample, kind: move.type, channel, value };
  const controller = checkRange(site, 'controller', move.controller, 0, 127);
  return { sample, kind: 'controlChange', channel, controller, value };
}

/**
 * A set is one entry. A ramp is `rampPoints` with whole values: a point equal to the last kept one is left out, except the
 * end point (specs/krate-demo-phase25/spec.md DS9). Its end time is rounded once, like a note-off, so a later movement at
 * that time never lands before it.
 */
function expandControl(
  site: Site,
  startMs: number,
  form: Extract<MidiForm, { kind: 'control' }>,
  blockSize: number | undefined,
  toSample: ToSample,
  out: WireMidiEntry[],
): void {
  const start = toSample(startMs);
  const target = controllerEntry(site, form, start);
  if (form.ramp === undefined) {
    out.push(target);
    return;
  }
  const from = checkRange(site, 'ramp.from', form.ramp.from, 0, VALUE_MAX[form.type]);
  if (blockSize === undefined) throw new RangeError(`${where(site)}: a ramp needs the block size`);
  const end = toSample(startMs + form.ramp.durationMs);
  let kept: number | undefined;
  for (const point of rampPoints(start, from, target.value, end - start, blockSize)) {
    const value = Math.round(point.value);
    if (value === kept && point.sample !== end) continue;
    out.push({ ...target, sample: point.sample, value });
    kept = value;
  }
}

function expandSequence(
  formIndex: number,
  startMs: number,
  steps: Extract<MidiForm, { kind: 'sequence' }>['steps'],
  toSample: ToSample,
  out: WireMidiEntry[],
): void {
  let cursorMs = startMs;
  const events: { readonly step: number; readonly entry: WireMidiEntry }[] = [];
  steps.forEach((s, step) => {
    if (s.kind === 'wait') {
      cursorMs += s.durationMs;
      return;
    }
    const site: Site = { form: formIndex, step };
    const event = s.event;
    const sample = toSample(cursorMs + event.timeMs);
    if (event.type === 'controlChange' || event.type === 'pitchBend') {
      events.push({ step, entry: controllerEntry(site, { ...event, type: event.type }, sample) });
      return;
    }
    const channel = checkRange(site, 'channel', event.channel ?? 0, 0, 15);
    const note = checkRange(site, 'note', event.note, 0, 127);
    if (event.type === 'noteOn') {
      const velocity = checkRange(site, 'velocity', event.velocity, 1, 127);
      events.push({ step, entry: { sample, kind: 'noteOn', channel, note, velocity } });
    } else if (event.velocity === undefined) {
      events.push({ step, entry: { sample, kind: 'noteOff', channel, note } });
    } else {
      const velocity = checkRange(site, 'velocity', event.velocity, 0, 127);
      events.push({ step, entry: { sample, kind: 'noteOff', channel, note, velocity } });
    }
  });

  // FR-105: every noteOn needs a later noteOff of the same channel and note.
  events.forEach(({ step, entry }, i) => {
    if (entry.kind !== 'noteOn') return;
    const released = events
      .slice(i + 1)
      .some((e) => e.entry.kind === 'noteOff' && e.entry.channel === entry.channel && e.entry.note === entry.note);
    if (!released) {
      const site: Site = { form: formIndex, step };
      throw new HostAdapterError(
        'missing_note_off',
        `${where(site)}: noteOn of channel ${String(entry.channel)} note ${String(entry.note)} has no later noteOff`,
        { ...site, channel: entry.channel, note: entry.note },
      );
    }
  });
  for (const { entry } of events) out.push(entry);
}

/**
 * Expands the forms to note, controller and program entries in ascending sample order (entries of one sample keep their
 * form order). A top-level wait advances the millisecond cursor every later form's `atMs` is relative to; a sequence's
 * waits advance its own cursor. Each event is rounded once, `msToSamples(cursorMs + timeMs)`. Throws a
 * `HostAdapterError` naming the form index (and step) before returning any entry. `blockSize` is needed by a ramp only;
 * a ramp without it is a RangeError (specs/krate-demo-phase25/plan.md section 3.7).
 */
export function expandMidi(
  forms: readonly MidiForm[], options: { readonly sampleRate: number; readonly blockSize?: number },
): readonly WireMidiEntry[] {
  const entries: WireMidiEntry[] = [];
  const toSample: ToSample = (ms) => msToSamples(ms, options.sampleRate);
  let cursorMs = 0;
  forms.forEach((form, index) => {
    switch (form.kind) {
      case 'wait':
        cursorMs += form.durationMs;
        break;
      case 'note':
        expandNotes({ form: index }, cursorMs + form.atMs, [form.note], form.velocity, form.durationMs, form.channel, toSample, entries);
        break;
      case 'chord':
        expandNotes({ form: index }, cursorMs + form.atMs, form.notes, form.velocity, form.durationMs, form.channel, toSample, entries);
        break;
      case 'sequence':
        expandSequence(index, cursorMs + form.atMs, form.steps, toSample, entries);
        break;
      case 'control':
        expandControl({ form: index }, cursorMs + form.atMs, form, options.blockSize, toSample, entries);
        break;
      case 'program':
        entries.push({
          sample: toSample(cursorMs + form.atMs),
          kind: 'programChange',
          channel: checkRange({ form: index }, 'channel', form.channel ?? 0, 0, 15),
          // The upper limit is the count of the plugin: the validator and the host hold it (FR-005, FR-016).
          program: checkRange({ form: index }, 'program', form.program, 0, Number.MAX_SAFE_INTEGER),
        });
        break;
    }
  });

  // Array.prototype.sort is stable (ES2019), so entries of one sample keep their form order.
  return entries.sort((a, b) => Number(a.sample) - Number(b.sample));
}
