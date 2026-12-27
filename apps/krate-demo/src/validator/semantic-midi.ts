// MIDI element rules (spec FR-004, FR-025; plan section 3.10): values, order and note-off pairing, for `play_note`,
// `play_chord`, `play_events` and a `play_pattern`'s catalog events (FR-024); the values of the controller and program
// actions, and what the plugin does not listen to (specs/krate-demo-phase25/plan.md section 3.9, FR-030, FR-034).
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1).

import type { ControllerType, MidiEvent } from '../host/midi.ts';
import type { MidiIndex } from './catalog.ts';
import { finding, nearestIds } from './findings.ts';
import type { Allowed, Finding } from './findings.ts';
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

const inRange = (n: number, max: number): boolean => Number.isInteger(n) && n >= 0 && n <= max;

/** `channels 0 to 3, 5`: runs of neighbours joined. */
function channelText(channels: ReadonlySet<number>): string {
  const runs: { first: number; last: number }[] = [];
  for (const c of [...channels].sort((a, b) => a - b)) {
    const run = runs.at(-1);
    if (run !== undefined && c === run.last + 1) run.last = c;
    else runs.push({ first: c, last: c });
  }
  const text = runs.map((r) => (r.first === r.last ? String(r.first) : `${String(r.first)} to ${String(r.last)}`)).join(', ');
  return `${channels.size === 1 ? 'channel' : 'channels'} ${text}`;
}

/** What an action or event moves: a controller, or the program. */
interface Moved { readonly type: ControllerType | 'programChange'; readonly controller?: number | undefined; readonly channel: number }

/**
 * FR-034: why the plugin cannot follow the movement, its four causes in the order of the plan's table; undefined when it
 * can. A channel or controller outside its range is `midi_value_out_of_range` alone, because no entry can exist for it.
 */
function unavailable(midi: MidiIndex, moved: Moved): { readonly allowed: Allowed; readonly message: string } | undefined {
  const { type, controller, channel } = moved;
  if (!midi.known) {
    return {
      allowed: { description: 'a snapshot that says what the plugin listens to' },
      message: 'the snapshot was made before krate-demo stored what the plugin listens to; run `krate-demo metadata` again.',
    };
  }
  if (type === 'programChange' && midi.programs.length === 0) {
    return { allowed: { description: 'no program_change: the plugin has no programs' }, message: 'the plugin has no programs.' };
  }
  if (!inRange(channel, 15) || (type === 'controlChange' && (controller === undefined || !inRange(controller, 127)))) return undefined;

  const nameOf = (t: string, c: number | undefined): string => (c === undefined ? t : `${t} ${String(c)}`);
  const what = `${nameOf(type, controller)} on channel ${String(channel)}`;
  let entries: readonly string[];
  if (type === 'programChange') {
    if (midi.programsAt(channel) !== undefined) return undefined;
    entries = midi.programs.map((p) => `${type} on ${channelText(p.channels)}`);
  } else {
    const entry = midi.controllerAt(type, controller, channel);
    if (entry?.parameterId !== undefined) {
      return {
        allowed: { values: [entry.parameterId] },
        message: `${controller === undefined ? type : `controller ${String(controller)}`} moves the parameter \`${entry.parameterId}\`; `
          + 'use `set_parameter` on it.',
      };
    }
    if (entry !== undefined) return undefined;
    entries = midi.controllers.map((e) => `${nameOf(e.type, e.controller)} on ${channelText(e.channels)}`
      + (e.parameterId === undefined ? '' : ` (moves ${e.parameterId}: use set_parameter)`));
  }
  return {
    allowed: entries.length === 0 ? { description: 'no controller: the plugin listens to none' } : nearestIds(entries, what),
    message: `the plugin does not listen to ${what}.`,
  };
}

/** At most one `midi_control_unavailable` for the action or event `value` at `path`. */
function checkAvailable(out: Out, midi: MidiIndex, path: string, value: unknown, prefix: string, moved: Moved): void {
  const cause = unavailable(midi, moved);
  if (cause !== undefined) push(out, 'midi_control_unavailable', path, value, cause.allowed, prefix + cause.message);
}

/** The pairing key of a note event: channel (absent means 0) and note. */
function keyOf(e: MidiEvent): string | undefined {
  return e.note === undefined ? undefined : `${String(e.channel ?? 0)}:${String(e.note)}`;
}

/** One list of events (a `play_events` action or a pattern), checked like `play_events` (FR-024, FR-025). */
function checkEvents(out: Out, midi: MidiIndex, site: Site, events: readonly MidiEvent[]): void {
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
        range(out, site, `${label}: controller`, ['events', k, 'controller'], e.controller, 0, 127, true);
        range(out, site, `${label}: control value`, ['events', k, 'value'], e.value, 0, 127, true);
        break;
      case 'pitchBend':
        range(out, site, `${label}: pitch-bend value`, ['events', k, 'value'], e.value, 0, 16383, true);
        break;
    }
    if (e.type === 'controlChange' || e.type === 'pitchBend') {
      checkAvailable(out, midi, site.at('events', k), site.valueAt(e), `${label}: `,
        { type: e.type, controller: e.type === 'controlChange' ? e.controller : undefined, channel: e.channel ?? 0 });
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
  const { midi } = input.catalog;
  const available = (type: Moved['type'], controller?: number): void => {
    checkAvailable(out, midi, pointer(...path), a, '', { type, controller, channel: 'channel' in a ? a.channel ?? 0 : 0 });
  };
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
      checkEvents(out, midi, fileSite, a.events);
      break;
    case 'play_pattern': {
      const pattern = input.catalog.patterns.get(a.patternId);
      if (pattern === undefined) break; // unknown_pattern is the references family's
      const at = pointer(...path, 'patternId');
      checkEvents(out, midi, {
        at: () => at,
        valueAt: () => a.patternId,
        name: (k) => `pattern ${a.patternId} event ${String(k)}`,
      }, pattern.events);
      break;
    }
    case 'pitch_bend':
      range(out, fileSite, 'value', ['value'], a.value, 0, 16383, true);
      range(out, fileSite, 'channel', ['channel'], a.channel, 0, 15, false);
      available('pitchBend');
      break;
    case 'mod_wheel':
    case 'aftertouch':
      range(out, fileSite, 'value', ['value'], a.value, 0, 127, true);
      range(out, fileSite, 'channel', ['channel'], a.channel, 0, 15, false);
      if (a.action === 'mod_wheel') available('controlChange', 1);
      else available('channelPressure');
      break;
    case 'sustain_pedal':
      range(out, fileSite, 'channel', ['channel'], a.channel, 0, 15, false);
      available('controlChange', 64);
      break;
    case 'control_change':
      range(out, fileSite, 'controller', ['controller'], a.controller, 0, 127, true);
      range(out, fileSite, 'value', ['value'], a.value, 0, 127, true);
      range(out, fileSite, 'channel', ['channel'], a.channel, 0, 15, false);
      available('controlChange', a.controller);
      break;
    case 'program_change': {
      range(out, fileSite, 'channel', ['channel'], a.channel, 0, 15, false);
      available('programChange');
      const programs = midi.programsAt(a.channel ?? 0); // none: the range is unknown, and the program is unavailable
      if (programs !== undefined) range(out, fileSite, 'program', ['program'], a.program, 0, programs.count - 1, true);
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
