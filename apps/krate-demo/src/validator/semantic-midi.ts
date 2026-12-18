// MIDI element rules (spec FR-004, FR-025, FR-028; plan section 3.10): values, order, note-off pairing, unsupported
// event types, for `play_note`, `play_chord`, `play_events` and a `play_pattern`'s catalog events (FR-024).
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1).

import type { MidiEvent } from '../host/midi.ts';
import { finding } from './findings.ts';
import type { Allowed, Finding } from './findings.ts';
import type { HostProfile } from './host-profile.ts';
import { pointer } from './pointer.ts';
import type { RuleId } from './rules.ts';
import type { FamilyInput } from './semantic-input.ts';
import type { DemoFileAction } from './types.ts';

/** Where a value sits: a member of the file (`at` gives its pointer, `valueAt` its content) or a pattern's event. */
interface Site {
  /** The pointer of a member below the site; a pattern's events all report at the action's `/patternId`. */
  readonly at: (...tokens: readonly (string | number)[]) => string;
  /** The value reported with a finding at `at(...tokens)`; a pattern reports its ID. */
  readonly valueAt: (member: unknown) => unknown;
  /** The words naming an event in a message: `event 3` or `pattern pattern.x event 3`. */
  readonly name: (k: number) => string;
}

type Out = Finding[];

/** The capability reason, worded as the host words it (src/host/midi.ts:25), from the host profile's list. */
function capabilityReason(profile: HostProfile): string {
  return `host.capabilities declares midi.supported [${profile.midi.supported.join(', ')}] and lists it as unsupported (FR-051)`;
}

function push(out: Out, rule: RuleId, path: string, value: unknown, allowed: Allowed, message: string): void {
  out.push(finding(rule, path, { ...(value === undefined ? {} : { value }), allowed, message }));
}

/** FR-004: an integer in min..max; an absent member is out of range only when `required`. */
function range(
  out: Out, site: Site, what: string, tokens: readonly (string | number)[], value: number | undefined,
  min: number, max: number, required: boolean,
): void {
  if (value === undefined) {
    if (required) {
      push(out, 'midi_value_out_of_range', site.at(...tokens), site.valueAt(undefined), { min, max },
        `${what} is missing; it must be ${String(min)} to ${String(max)}.`);
    }
    return;
  }
  if (Number.isInteger(value) && value >= min && value <= max) return;
  push(out, 'midi_value_out_of_range', site.at(...tokens), site.valueAt(value), { min, max },
    `${what} ${String(value)} is outside ${String(min)} to ${String(max)}.`);
}

/** The pairing key of a note event: channel (absent means 0) and note. */
function keyOf(e: MidiEvent): string | undefined {
  return e.note === undefined ? undefined : `${String(e.channel ?? 0)}:${String(e.note)}`;
}

/** One list of events (a `play_events` action or a pattern), checked like `play_events` (FR-024, FR-025, FR-028). */
function checkEvents(out: Out, site: Site, events: readonly MidiEvent[], profile: HostProfile): void {
  const supported: readonly string[] = profile.midi.supported;
  events.forEach((e, k) => {
    const label = site.name(k);
    if (k > 0) {
      const previous = events[k - 1]?.timeMs ?? 0;
      if (e.timeMs < previous) {
        push(out, 'midi_events_out_of_order', site.at('events', k, 'timeMs'), site.valueAt(e.timeMs),
          { description: `a timeMs of ${String(previous)} or more (the previous event's)` },
          `${label}: timeMs ${String(e.timeMs)} is before the previous event's ${String(previous)}.`);
      }
    }
    if (!supported.includes(e.type)) {
      push(out, 'midi_type_not_supported', site.at('events', k, 'type'), site.valueAt(e.type), { values: [...supported] },
        `${label}: ${e.type} is not supported: ${capabilityReason(profile)}`);
    }
    range(out, site, `${label}: channel`, ['events', k, 'channel'], e.channel, 0, 15, false);
    switch (e.type) {
      case 'noteOn':
        range(out, site, `${label}: note`, ['events', k, 'note'], e.note, 0, 127, true);
        range(out, site, `${label}: noteOn velocity`, ['events', k, 'velocity'], e.velocity, 1, 127, true);
        break;
      case 'noteOff':
        range(out, site, `${label}: note`, ['events', k, 'note'], e.note, 0, 127, true);
        range(out, site, `${label}: noteOff velocity`, ['events', k, 'velocity'], e.velocity, 0, 127, false);
        break;
      case 'controlChange':
        range(out, site, `${label}: controller`, ['events', k, 'controller'], e.controller, 0, 127, false);
        range(out, site, `${label}: control value`, ['events', k, 'value'], e.value, 0, 127, false);
        break;
      case 'pitchBend':
        range(out, site, `${label}: pitch-bend value`, ['events', k, 'value'], e.value, 0, 16383, false);
        break;
    }
  });

  // Pairing in file order: a noteOn needs a later noteOff of its channel and note; a noteOff needs a held noteOn.
  const held = new Set<string>();
  events.forEach((e, k) => {
    const key = keyOf(e);
    if (key === undefined) return;
    const where = `${site.name(k)}: channel ${String(e.channel ?? 0)} note ${String(e.note)}`;
    if (e.type === 'noteOn') {
      held.add(key);
      const released = events.slice(k + 1).some((o) => o.type === 'noteOff' && keyOf(o) === key);
      if (!released) {
        push(out, 'missing_note_off', site.at('events', k), site.valueAt(e),
          { description: `a later noteOff of channel ${String(e.channel ?? 0)} note ${String(e.note)} in the same action` },
          `${where}: the noteOn has no later noteOff.`);
      }
    } else if (e.type === 'noteOff') {
      if (!held.delete(key)) {
        push(out, 'unmatched_note_off', site.at('events', k), site.valueAt(e),
          { description: `an earlier held noteOn of channel ${String(e.channel ?? 0)} note ${String(e.note)} in the same action` },
          `${where}: the noteOff has no earlier held noteOn.`);
      }
    }
  });
}

/** One structurally valid `midi` action at `path`. */
function checkAction(out: Out, input: FamilyInput, a: Extract<DemoFileAction, { type: 'midi' }>, path: readonly (string | number)[]): void {
  const fileSite: Site = { at: (...t) => pointer(...path, ...t), valueAt: (v) => v, name: (k) => `event ${String(k)}` };
  switch (a.action) {
    case 'play_note':
      range(out, fileSite, 'note', ['note'], a.note, 0, 127, true);
      range(out, fileSite, 'velocity', ['velocity'], a.velocity, 1, 127, true);
      range(out, fileSite, 'channel', ['channel'], a.channel, 0, 15, false);
      break;
    case 'play_chord':
      a.notes.forEach((n, k) => { range(out, fileSite, `notes[${String(k)}]`, ['notes', k], n, 0, 127, true); });
      range(out, fileSite, 'velocity', ['velocity'], a.velocity, 1, 127, true);
      range(out, fileSite, 'channel', ['channel'], a.channel, 0, 15, false);
      break;
    case 'play_events':
      checkEvents(out, fileSite, a.events, input.context.hostProfile);
      break;
    case 'play_pattern': {
      const pattern = input.catalog.patterns.get(a.patternId);
      if (pattern === undefined) break; // unknown_pattern is the references family's
      const at = pointer(...path, 'patternId');
      checkEvents(out, {
        at: () => at,
        valueAt: () => a.patternId,
        name: (k) => `pattern ${a.patternId} event ${String(k)}`,
      }, pattern.events, input.context.hostProfile);
      break;
    }
  }
}

function isObject(v: unknown): v is Record<string, unknown> {
  return typeof v === 'object' && v !== null && !Array.isArray(v);
}

/** PD8: every `midi` action with no schema finding at or below it; the segments and actions are guarded first. */
export function midiFindings(input: FamilyInput): readonly Finding[] {
  const out: Out = [];
  const root: unknown = input.doc;
  const segments: unknown = isObject(root) ? root.segments : undefined;
  if (!Array.isArray(segments)) return out;
  segments.forEach((segment: unknown, i) => {
    if (!isObject(segment) || !Array.isArray(segment.actions)) return;
    (segment.actions as readonly unknown[]).forEach((action, j) => {
      if (!isObject(action) || action.type !== 'midi' || !input.valid(pointer('segments', i, 'actions', j))) return;
      checkAction(out, input, action as unknown as Extract<DemoFileAction, { type: 'midi' }>, ['segments', i, 'actions', j]);
    });
  });
  return out;
}
