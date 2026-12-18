// The MIDI rule family (specs/krate-demo-phase7/tasks.md T053; plan section 3.10 "MIDI (FR-025)"; spec FR-004,
// FR-024, FR-025, FR-028): ranges, event order, note-off pairing and unsupported event types, for `play_note`,
// `play_chord`, `play_events` and a pattern's events. Every file is validated end to end through `validateDemo`.

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import type { Snapshot } from '../../src/metadata/types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import type { Finding } from '../../src/validator/findings.ts';
import type { RuleId } from '../../src/validator/rules.ts';
import { demoBytes, exampleContext, exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';

const MIDI_RULES: ReadonlySet<RuleId> = new Set<RuleId>([
  'midi_value_out_of_range', 'midi_events_out_of_order', 'missing_note_off', 'unmatched_note_off',
  'midi_type_not_supported',
]);

const ACTION = '/segments/0/actions/0';

/** The MIDI family's findings for a one-segment file of `actions` followed by a 3 s wait. */
function midiOf(actions: readonly unknown[], context?: Partial<ValidationContext>): readonly Finding[] {
  const doc = oneSegmentFile([...actions, { type: 'wait', durationMs: 3000 }]);
  return validateDemo(demoBytes(doc), exampleContext(context)).report.findings.filter((f) => MIDI_RULES.has(f.ruleId));
}

const keys = (list: readonly Finding[]): readonly string[] => list.map((f) => `${f.ruleId} ${f.path}`);

const on = (timeMs: number, note: number, extra?: Record<string, unknown>): unknown =>
  ({ timeMs, type: 'noteOn', note, velocity: 100, ...extra });
const off = (timeMs: number, note: number, extra?: Record<string, unknown>): unknown =>
  ({ timeMs, type: 'noteOff', note, ...extra });
const events = (...list: readonly unknown[]): unknown => ({ type: 'midi', action: 'play_events', events: list });

/** The capability reason the host quotes (src/host/midi.ts:25), read from the source so the two cannot drift. */
function hostCapabilityReason(): string {
  const source = fs.readFileSync(fileURLToPath(new URL('../../src/host/midi.ts', import.meta.url)), 'utf8');
  const match = /const CAPABILITY_REASON = '([^']+)';/.exec(source);
  if (match?.[1] === undefined) throw new Error('src/host/midi.ts: CAPABILITY_REASON not found');
  return match[1];
}

describe('ranges (FR-004, midi_value_out_of_range)', () => {
  it('note 128, channel 16 and a noteOn velocity 0 are refused at their members', () => {
    const found = midiOf([events(on(0, 128), off(500, 128), on(600, 60, { channel: 16 }), off(700, 60, { channel: 16 }),
      on(800, 62, { velocity: 0 }), off(900, 62))]);
    expect(keys(found)).toEqual([
      `midi_value_out_of_range ${ACTION}/events/0/note`,
      `midi_value_out_of_range ${ACTION}/events/1/note`,
      `midi_value_out_of_range ${ACTION}/events/2/channel`,
      `midi_value_out_of_range ${ACTION}/events/3/channel`,
      `midi_value_out_of_range ${ACTION}/events/4/velocity`,
    ]);
    const [note, , channel, , velocity] = found;
    expect(note).toMatchObject({ value: 128, allowed: { min: 0, max: 127 } });
    expect(channel).toMatchObject({ value: 16, allowed: { min: 0, max: 15 } });
    expect(velocity).toMatchObject({ value: 0, allowed: { min: 1, max: 127 } });
    expect(velocity?.message).toContain('noteOn velocity 0');
  });

  it('a noteOff with velocity 0 is accepted; 128 is refused', () => {
    expect(midiOf([events(on(0, 60), off(500, 60, { velocity: 0 }))])).toEqual([]);
    const found = midiOf([events(on(0, 60), off(500, 60, { velocity: 128 }))]);
    expect(keys(found)).toEqual([`midi_value_out_of_range ${ACTION}/events/1/velocity`]);
    expect(found[0]).toMatchObject({ value: 128, allowed: { min: 0, max: 127 } });
  });

  it('play_note and play_chord: note, velocity and channel', () => {
    expect(midiOf([{ type: 'midi', action: 'play_note', note: 127, velocity: 1, durationMs: 500, channel: 15 }])).toEqual([]);
    expect(keys(midiOf([{ type: 'midi', action: 'play_note', note: 128, velocity: 0, durationMs: 500, channel: 16 }]))).toEqual([
      `midi_value_out_of_range ${ACTION}/channel`,
      `midi_value_out_of_range ${ACTION}/note`,
      `midi_value_out_of_range ${ACTION}/velocity`,
    ]);
    expect(keys(midiOf([{ type: 'midi', action: 'play_chord', notes: [60, -1, 128], velocity: 128, durationMs: 500 }]))).toEqual([
      `midi_value_out_of_range ${ACTION}/notes/1`,
      `midi_value_out_of_range ${ACTION}/notes/2`,
      `midi_value_out_of_range ${ACTION}/velocity`,
    ]);
  });

  it('a noteOn without a note or a velocity is refused at the missing member, without a value', () => {
    const found = midiOf([events({ timeMs: 0, type: 'noteOn' }, off(500, 60))]);
    expect(keys(found)).toContain(`midi_value_out_of_range ${ACTION}/events/0/note`);
    expect(keys(found)).toContain(`midi_value_out_of_range ${ACTION}/events/0/velocity`);
    for (const f of found.filter((x) => x.path.startsWith(`${ACTION}/events/0/`))) expect(Object.hasOwn(f, 'value')).toBe(false);
  });

  it('channel absent means 0', () => {
    expect(midiOf([events(on(0, 60), off(500, 60, { channel: 0 }))])).toEqual([]);
    expect(midiOf([events(on(0, 60, { channel: 0 }), off(500, 60))])).toEqual([]);
    expect(keys(midiOf([events(on(0, 60), off(500, 60, { channel: 1 }))]))).toEqual([
      `missing_note_off ${ACTION}/events/0`,
      `unmatched_note_off ${ACTION}/events/1`,
    ]);
  });
});

describe('order and pairing (FR-025)', () => {
  it('timeMs 500 then 400 is midi_events_out_of_order at the second event', () => {
    const found = midiOf([events(on(500, 60), off(400, 60))]);
    expect(keys(found)).toEqual([`midi_events_out_of_order ${ACTION}/events/1/timeMs`]);
    expect(found[0]?.value).toBe(400);
    expect(found[0]?.allowed).toEqual({ description: expect.stringContaining('500') as unknown });
    expect(midiOf([events(on(400, 60), off(400, 60))])).toEqual([]);
  });

  it('a noteOn with no later noteOff of the same channel and note is missing_note_off at the event', () => {
    const found = midiOf([events(on(0, 60), off(500, 61), on(600, 61), off(900, 61))]);
    expect(keys(found)).toEqual([
      `missing_note_off ${ACTION}/events/0`,
      `unmatched_note_off ${ACTION}/events/1`,
    ]);
    expect(found[0]?.value).toEqual(on(0, 60));
  });

  it('a noteOff with no earlier noteOn is unmatched_note_off', () => {
    expect(keys(midiOf([events(off(0, 60), on(100, 60), off(500, 60))]))).toEqual([`unmatched_note_off ${ACTION}/events/0`]);
    expect(keys(midiOf([events(on(0, 60), off(500, 60), off(600, 60))]))).toEqual([`unmatched_note_off ${ACTION}/events/2`]);
  });
});

describe('host support (FR-028, midi_type_not_supported)', () => {
  it('a controlChange is refused at its type with the host capability reason', () => {
    const found = midiOf([events(on(0, 60), { timeMs: 100, type: 'controlChange', controller: 1, value: 64 }, off(500, 60))]);
    expect(keys(found)).toEqual([`midi_type_not_supported ${ACTION}/events/1/type`]);
    expect(found[0]?.value).toBe('controlChange');
    expect(found[0]?.allowed).toEqual({ values: ['noteOn', 'noteOff'] });
    expect(found[0]?.message).toContain(hostCapabilityReason());
  });

  it('a pitchBend likewise; its value range is 0 to 16383', () => {
    expect(keys(midiOf([events(on(0, 60), { timeMs: 100, type: 'pitchBend', value: 16383 }, off(500, 60))]))).toEqual([
      `midi_type_not_supported ${ACTION}/events/1/type`,
    ]);
    expect(keys(midiOf([events(on(0, 60), { timeMs: 100, type: 'pitchBend', value: 16384 }, off(500, 60))]))).toEqual([
      `midi_type_not_supported ${ACTION}/events/1/type`,
      `midi_value_out_of_range ${ACTION}/events/1/value`,
    ]);
  });
});

describe('patterns (FR-024: a pattern\'s events are checked like play_events)', () => {
  /** The example snapshot with `pattern.low_pulse`'s events replaced. */
  function contextWithPattern(eventsOfPattern: readonly unknown[]): Partial<ValidationContext> {
    const snapshot = structuredClone(exampleSnapshot()) as unknown as { authoring: { patterns: { id: string; events: unknown }[] } };
    const pattern = snapshot.authoring.patterns.find((p) => p.id === 'pattern.low_pulse');
    if (pattern === undefined) throw new Error('example snapshot: pattern.low_pulse not found');
    pattern.events = eventsOfPattern;
    return { snapshot: snapshot as unknown as Snapshot };
  }
  const play = { type: 'midi', action: 'play_pattern', patternId: 'pattern.low_pulse' };

  it('the example patterns are accepted', () => {
    expect(midiOf([play])).toEqual([]);
    expect(midiOf([{ type: 'midi', action: 'play_pattern', patternId: 'pattern.chord_stab' }])).toEqual([]);
  });

  it('a pattern without a note-off is missing_note_off at the action\'s patternId', () => {
    const found = midiOf([play], contextWithPattern([on(0, 36), off(400, 36), on(500, 36)]));
    expect(keys(found)).toEqual([`missing_note_off ${ACTION}/patternId`]);
    expect(found[0]?.value).toBe('pattern.low_pulse');
    expect(found[0]?.message).toContain('pattern.low_pulse');
  });

  it('every other rule reaches a pattern\'s events, at the patternId', () => {
    const found = midiOf([play], contextWithPattern([
      on(500, 36), off(400, 36), on(450, 128), off(460, 128), { timeMs: 470, type: 'controlChange', controller: 7, value: 1 },
      off(480, 40),
    ]));
    expect([...new Set(found.map((f) => f.ruleId))].sort()).toEqual([
      'midi_events_out_of_order', 'midi_type_not_supported', 'midi_value_out_of_range', 'unmatched_note_off',
    ]);
    for (const f of found) expect(f.path).toBe(`${ACTION}/patternId`);
  });

  it('an unknown pattern is not this family\'s', () => {
    expect(midiOf([{ type: 'midi', action: 'play_pattern', patternId: 'pattern.nope' }])).toEqual([]);
  });
});

describe('structure (PD8)', () => {
  it('an action with a schema finding is not checked', () => {
    expect(midiOf([events(on(0, 128), off(500, 128), { timeMs: 'x', type: 'noteOn' })])).toEqual([]);
  });
});
