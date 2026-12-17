// MIDI forms to note entries in samples (specs/krate-demo-phase5/plan.md section 3.21 `midi.ts`; FR-105, DS10). The
// cursor advances in milliseconds and each event is rounded once, so waits do not accumulate rounding error (T061).

import { HostAdapterError } from './errors.ts';
import type { WireNoteEntry } from './protocol.ts';
import { msToSamples } from './transitions.ts';

export interface MidiEvent {
  readonly timeMs: number;
  readonly type: 'noteOn' | 'noteOff' | 'controlChange' | 'pitchBend';
  readonly channel?: number;
  readonly note?: number;
  readonly velocity?: number;
  readonly controller?: number;
  readonly value?: number;
}

export type MidiForm =
  | { readonly kind: 'note'; readonly atMs: number; readonly note: number; readonly velocity: number; readonly durationMs: number; readonly channel?: number }
  | { readonly kind: 'chord'; readonly atMs: number; readonly notes: readonly number[]; readonly velocity: number; readonly durationMs: number; readonly channel?: number }
  | { readonly kind: 'sequence'; readonly atMs: number; readonly steps: readonly ({ readonly kind: 'event'; readonly event: MidiEvent } | { readonly kind: 'wait'; readonly durationMs: number })[] }
  | { readonly kind: 'wait'; readonly durationMs: number };

/** FR-051: what `host.capabilities` declares, quoted in the `unsupported_event_type` reason. */
const CAPABILITY_REASON = 'host.capabilities declares midi.supported [noteOn, noteOff] and lists it as unsupported (FR-051)';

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

/** An entry with the millisecond time it lands on; rounded to a sample once, at the end. */
interface Timed {
  readonly ms: number;
  readonly kind: 'noteOn' | 'noteOff';
  readonly channel: number;
  readonly note: number;
  readonly velocity?: number;
}

function expandNotes(
  site: Site,
  startMs: number,
  notes: readonly number[],
  velocity: number,
  durationMs: number,
  channel: number | undefined,
  out: Timed[],
): void {
  const ch = checkRange(site, 'channel', channel ?? 0, 0, 15);
  const vel = checkRange(site, 'velocity', velocity, 1, 127);
  const checked = notes.map((n) => checkRange(site, 'note', n, 0, 127));
  for (const note of checked) out.push({ ms: startMs, kind: 'noteOn', channel: ch, note, velocity: vel });
  for (const note of checked) out.push({ ms: startMs + durationMs, kind: 'noteOff', channel: ch, note });
}

function expandSequence(
  formIndex: number,
  startMs: number,
  steps: Extract<MidiForm, { kind: 'sequence' }>['steps'],
  out: Timed[],
): void {
  let cursorMs = startMs;
  const events: { readonly step: number; readonly entry: Timed }[] = [];
  steps.forEach((s, step) => {
    if (s.kind === 'wait') {
      cursorMs += s.durationMs;
      return;
    }
    const site: Site = { form: formIndex, step };
    const event = s.event;
    if (event.type !== 'noteOn' && event.type !== 'noteOff') {
      throw new HostAdapterError(
        'unsupported_event_type',
        `${where(site)}: ${event.type} is not supported: ${CAPABILITY_REASON}`,
        { ...site, type: event.type },
      );
    }
    const channel = checkRange(site, 'channel', event.channel ?? 0, 0, 15);
    const note = checkRange(site, 'note', event.note, 0, 127);
    const ms = cursorMs + event.timeMs;
    if (event.type === 'noteOn') {
      const velocity = checkRange(site, 'velocity', event.velocity, 1, 127);
      events.push({ step, entry: { ms, kind: 'noteOn', channel, note, velocity } });
    } else if (event.velocity === undefined) {
      events.push({ step, entry: { ms, kind: 'noteOff', channel, note } });
    } else {
      const velocity = checkRange(site, 'velocity', event.velocity, 0, 127);
      events.push({ step, entry: { ms, kind: 'noteOff', channel, note, velocity } });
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
 * Expands the forms to `noteOn` / `noteOff` entries in ascending sample order (entries of one sample keep their form
 * order). A top-level wait advances the millisecond cursor every later form's `atMs` is relative to; a sequence's
 * waits advance its own cursor. Each event is rounded once, `msToSamples(cursorMs + timeMs)`. Throws a
 * `HostAdapterError` naming the form index (and step) before returning any entry.
 */
export function expandMidi(forms: readonly MidiForm[], options: { readonly sampleRate: number }): readonly WireNoteEntry[] {
  const timed: Timed[] = [];
  let cursorMs = 0;
  forms.forEach((form, index) => {
    switch (form.kind) {
      case 'wait':
        cursorMs += form.durationMs;
        break;
      case 'note':
        expandNotes({ form: index }, cursorMs + form.atMs, [form.note], form.velocity, form.durationMs, form.channel, timed);
        break;
      case 'chord':
        expandNotes({ form: index }, cursorMs + form.atMs, form.notes, form.velocity, form.durationMs, form.channel, timed);
        break;
      case 'sequence':
        expandSequence(index, cursorMs + form.atMs, form.steps, timed);
        break;
    }
  });

  const entries = timed.map(({ ms, ...rest }): WireNoteEntry => ({ sample: msToSamples(ms, options.sampleRate), ...rest }));
  // Array.prototype.sort is stable (ES2019), so entries of one sample keep their form order.
  return entries.sort((a, b) => Number(a.sample) - Number(b.sample));
}
