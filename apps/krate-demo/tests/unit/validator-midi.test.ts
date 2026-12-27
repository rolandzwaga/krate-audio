// The MIDI rule family (specs/krate-demo-phase7/tasks.md T053; plan section 3.10 "MIDI (FR-025)"; spec FR-004,
// FR-024, FR-025; specs/krate-demo-phase25/spec.md FR-018, FR-030, FR-034, FR-040, FR-058, FR-059): ranges, event order
// and note-off pairing, for `play_note`, `play_chord`, `play_events` and a pattern's events; the ranges of the controller
// and program actions, and what the plugin does not listen to. Every file is validated end to end through `validateDemo`.

import { describe, expect, it } from 'vitest';

import type { Snapshot, SnapshotMidi } from '../../src/metadata/types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import type { Finding } from '../../src/validator/findings.ts';
import type { RuleId } from '../../src/validator/rules.ts';
import { demoBytes, exampleContext, exampleSnapshot, loadRuleFixture, oneSegmentFile } from '../helpers/demo-files.ts';

const MIDI_RULES: ReadonlySet<RuleId> = new Set<RuleId>([
  'midi_value_out_of_range', 'midi_events_out_of_order', 'missing_note_off', 'unmatched_note_off',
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

describe('controller events (specs/krate-demo-phase25/spec.md FR-018, FR-040)', () => {
  it('a controlChange and a pitchBend are not refused for their type: moved and returned, the file has no error', () => {
    const actions = [events(
      on(0, 60), { timeMs: 100, type: 'controlChange', controller: 1, value: 64 }, { timeMs: 200, type: 'pitchBend', value: 16383 },
      { timeMs: 300, type: 'controlChange', controller: 1, value: 0 }, { timeMs: 400, type: 'pitchBend', value: 8192 }, off(500, 60))];
    const { report } = validateDemo(demoBytes(oneSegmentFile([...actions, { type: 'wait', durationMs: 3000 }])), exampleContext());
    expect(keys(report.findings.filter((f) => f.severity === 'error'))).toEqual([]);
  });

  it('the value range of a pitchBend is 0 to 16383', () => {
    expect(midiOf([events(on(0, 60), { timeMs: 100, type: 'pitchBend', value: 16383 }, off(500, 60))])).toEqual([]);
    expect(keys(midiOf([events(on(0, 60), { timeMs: 100, type: 'pitchBend', value: 16384 }, off(500, 60))]))).toEqual([
      `midi_value_out_of_range ${ACTION}/events/1/value`,
    ]);
  });
});

const midi = (action: string, members: Record<string, unknown>): Record<string, unknown> => ({ type: 'midi', action, ...members });
const cc = (controller: number, value: number, extra?: Record<string, unknown>): unknown =>
  ({ timeMs: 100, type: 'controlChange', controller, value, ...extra });
const bend = (value: number, extra?: Record<string, unknown>): unknown => ({ timeMs: 100, type: 'pitchBend', value, ...extra });

/** The example snapshot with another `midi` member; `undefined` takes the member away. */
function contextWithMidi(member: SnapshotMidi | undefined): Partial<ValidationContext> {
  const snapshot: Omit<Snapshot, 'midi'> & { midi?: SnapshotMidi } = { ...exampleSnapshot() };
  if (member === undefined) delete snapshot.midi;
  else snapshot.midi = member;
  return { snapshot };
}

/** The range findings and `midi_control_unavailable` of a one-segment file of `actions` and a 3 s wait. */
function controlOf(actions: readonly unknown[], context?: Partial<ValidationContext>): readonly Finding[] {
  const doc = oneSegmentFile([...actions, { type: 'wait', durationMs: 3000 }]);
  return validateDemo(demoBytes(doc), exampleContext(context)).report.findings
    .filter((f) => f.ruleId === 'midi_control_unavailable' || f.ruleId === 'midi_value_out_of_range');
}

describe('ranges of controllers and programs (specs/krate-demo-phase25/spec.md FR-018, FR-030)', () => {
  // [the action, the member, the number, its range]: each number one step outside. The invented plugin has 8 programs.
  const outside: readonly (readonly [unknown, string, number, number, number])[] = [
    [midi('pitch_bend', { value: -1 }), 'value', -1, 0, 16383],
    [midi('pitch_bend', { value: 16384 }), 'value', 16384, 0, 16383],
    [midi('mod_wheel', { value: -1 }), 'value', -1, 0, 127],
    [midi('mod_wheel', { value: 128 }), 'value', 128, 0, 127],
    [midi('aftertouch', { value: -1 }), 'value', -1, 0, 127],
    [midi('aftertouch', { value: 128 }), 'value', 128, 0, 127],
    [midi('control_change', { controller: 1, value: -1 }), 'value', -1, 0, 127],
    [midi('control_change', { controller: 1, value: 128 }), 'value', 128, 0, 127],
    [midi('control_change', { controller: -1, value: 0 }), 'controller', -1, 0, 127],
    [midi('control_change', { controller: 128, value: 0 }), 'controller', 128, 0, 127],
    [midi('program_change', { program: -1 }), 'program', -1, 0, 7],
    [midi('program_change', { program: 8 }), 'program', 8, 0, 7],
    ...[-1, 16].flatMap((channel) => [
      midi('pitch_bend', { value: 0, channel }), midi('mod_wheel', { value: 0, channel }),
      midi('sustain_pedal', { down: false, channel }), midi('aftertouch', { value: 0, channel }),
      midi('control_change', { controller: 1, value: 0, channel }), midi('program_change', { program: 0, channel }),
    ].map((action) => [action, 'channel', channel, 0, 15] as const)),
    [events(cc(-1, 0)), 'events/0/controller', -1, 0, 127],
    [events(cc(128, 0)), 'events/0/controller', 128, 0, 127],
    [events(cc(1, -1)), 'events/0/value', -1, 0, 127],
    [events(cc(1, 128)), 'events/0/value', 128, 0, 127],
    [events(cc(1, 0, { channel: -1 })), 'events/0/channel', -1, 0, 15],
    [events(cc(1, 0, { channel: 16 })), 'events/0/channel', 16, 0, 15],
    [events(bend(-1)), 'events/0/value', -1, 0, 16383],
    [events(bend(16384)), 'events/0/value', 16384, 0, 16383],
    [events(bend(8192, { channel: -1 })), 'events/0/channel', -1, 0, 15],
    [events(bend(8192, { channel: 16 })), 'events/0/channel', 16, 0, 15],
  ];

  it.each(outside)('%j: %s %i is outside %i to %i, and nothing else is found', (action, member, value, min, max) => {
    const found = controlOf([action]);
    expect(keys(found)).toEqual([`midi_value_out_of_range ${ACTION}/${member}`]);
    expect(found[0]).toMatchObject({ value, allowed: { min, max } });
  });

  it('both ends of every range are accepted', () => {
    const inside = [
      ...[0, 16383].map((value) => midi('pitch_bend', { value, channel: 15 })),
      ...[0, 127].flatMap((value) =>
        [midi('mod_wheel', { value }), midi('aftertouch', { value }), midi('control_change', { controller: 1, value })]),
      ...[true, false].map((down) => midi('sustain_pedal', { down, channel: 15 })),
      ...[0, 7].map((program) => midi('program_change', { program, channel: 15 })),
      events(cc(1, 0), cc(1, 127), bend(0), bend(16383)),
    ];
    for (const action of inside) expect(keys(controlOf([action])), JSON.stringify(action)).toEqual([]);
  });

  it('a controlChange needs a controller and a value, a pitchBend a value: missing, no value is reported', () => {
    const found = controlOf([events({ timeMs: 0, type: 'controlChange' }, { timeMs: 0, type: 'pitchBend' })]);
    expect(keys(found)).toEqual([
      `midi_value_out_of_range ${ACTION}/events/0/controller`,
      `midi_value_out_of_range ${ACTION}/events/0/value`,
      `midi_value_out_of_range ${ACTION}/events/1/value`,
    ]);
    expect(found.map((f) => f.allowed)).toEqual([{ min: 0, max: 127 }, { min: 0, max: 127 }, { min: 0, max: 16383 }]);
    for (const f of found) expect(Object.hasOwn(f, 'value')).toBe(false);
  });
});

describe('midi_control_unavailable (specs/krate-demo-phase25/spec.md FR-034)', () => {
  /** Bend on 0 to 3 and 5, the wheel on 0, controller 7 on 0 to 14 with a catalog parameter; 8 programs on 0 to 2. */
  const LISTENS: SnapshotMidi = {
    controllers: [
      { type: 'pitchBend', name: 'Pitch Bend', channels: [0, 1, 2, 3, 5], default: 8192, target: 1 },
      { type: 'controlChange', controller: 1, name: 'Mod Wheel', channels: [0], default: 0, target: 2 },
      { type: 'controlChange', controller: 7, name: 'Cutoff', channels: Array.from({ length: 15 }, (_, c) => c), default: 64,
        target: 3, parameterId: 'filter.cutoff' },
    ],
    programs: [{ channels: [0, 1, 2], count: 8 }],
  };
  const ENTRIES = [
    'controlChange 1 on channel 0',
    'controlChange 7 on channels 0 to 14 (moves filter.cutoff: use set_parameter)',
    'pitchBend on channels 0 to 3, 5',
  ];

  /** The one finding of `action`; its value is the whole action or, for an event, that event. */
  function only(action: unknown, member: SnapshotMidi | undefined, path = ACTION, value = action): Finding {
    const found = controlOf([action], contextWithMidi(member));
    expect(keys(found)).toEqual([`midi_control_unavailable ${path}`]);
    const [f] = found;
    if (f === undefined) throw new Error('no finding');
    expect(f.severity).toBe('error');
    expect(f.value).toEqual(value);
    return f;
  }

  it.each([
    midi('pitch_bend', { value: 8192 }), midi('mod_wheel', { value: 0 }), midi('sustain_pedal', { down: false }),
    midi('aftertouch', { value: 0 }), midi('control_change', { controller: 7, value: 64 }), midi('program_change', { program: 200 }),
  ])('cause 1, no midi member in the snapshot: %j', (action) => {
    const f = only(action, undefined);
    expect(f.message).toBe('the snapshot was made before krate-demo stored what the plugin listens to; run `krate-demo metadata` again.');
    expect(f.allowed).toEqual({ description: 'a snapshot that says what the plugin listens to' });
  });

  it('cause 2, no programs at all, on whatever channel and with whatever number', () => {
    for (const action of [midi('program_change', { program: 0 }), midi('program_change', { program: 128, channel: 9 })]) {
      const f = only(action, { ...LISTENS, programs: [] });
      expect(f.message).toBe('the plugin has no programs.');
      expect(f.allowed).toEqual({ description: 'no program_change: the plugin has no programs' });
    }
  });

  it('cause 3, the controller moves a parameter of the catalog: the finding names it and set_parameter', () => {
    const f = only(midi('control_change', { controller: 7, value: 64 }), LISTENS);
    expect(f.message).toBe('controller 7 moves the parameter `filter.cutoff`; use `set_parameter` on it.');
    expect(f.allowed).toEqual({ values: ['filter.cutoff'] });

    const allMove = { ...LISTENS, controllers: LISTENS.controllers.map((c) => ({ ...c, parameterId: 'filter.cutoff' })) };
    expect(only(midi('pitch_bend', { value: 0 }), allMove).message)
      .toBe('pitchBend moves the parameter `filter.cutoff`; use `set_parameter` on it.');
  });

  it.each([
    [midi('pitch_bend', { value: 0, channel: 4 }), 'pitchBend on channel 4'],
    [midi('mod_wheel', { value: 0, channel: 1 }), 'controlChange 1 on channel 1'],
    [midi('sustain_pedal', { down: false }), 'controlChange 64 on channel 0'],
    [midi('aftertouch', { value: 0 }), 'channelPressure on channel 0'],
    [midi('control_change', { controller: 7, value: 0, channel: 15 }), 'controlChange 7 on channel 15'],
    [midi('control_change', { controller: 8, value: 0 }), 'controlChange 8 on channel 0'],
  ])('cause 4, no entry on this channel: %j', (action, what) => {
    const f = only(action, LISTENS);
    expect(f.message).toBe(`the plugin does not listen to ${what}.`);
    expect([...(f.allowed as { readonly values: readonly string[] }).values].sort()).toEqual(ENTRIES);
  });

  it('cause 4, a channel without programs: only this rule and no range, also for a program outside the count', () => {
    for (const program of [0, 8, -1]) {
      const f = only(midi('program_change', { program, channel: 3 }), LISTENS);
      expect(f.message).toBe('the plugin does not listen to programChange on channel 3.');
      expect(f.allowed).toEqual({ values: ['programChange on channels 0 to 2'] });
    }
  });

  it('cause 4, a plugin that listens to no controller says so', () => {
    const f = only(midi('mod_wheel', { value: 0 }), { controllers: [], programs: [] });
    expect(f.message).toBe('the plugin does not listen to controlChange 1 on channel 0.');
    expect(f.allowed).toEqual({ description: 'no controller: the plugin listens to none' });
  });

  it('a long list is cut to the nearest entries, as every list of a finding is', () => {
    const controllers = Array.from({ length: 40 }, (_, k) =>
      ({ type: 'controlChange' as const, controller: k, name: `C${String(k)}`, channels: [0], default: 0, target: k + 1 }));
    const { allowed } = only(midi('control_change', { controller: 100, value: 0 }), { controllers, programs: [] });
    expect(allowed).toMatchObject({ more: 32 });
    expect((allowed as { readonly values: readonly string[] }).values).toHaveLength(8);
  });

  it('the count of the plugin is the only upper limit of a program, also above 128 (FR-005, FR-016)', () => {
    const context = contextWithMidi({ ...LISTENS, programs: [{ channels: [0], count: 200 }] });
    expect(controlOf([midi('program_change', { program: 199 })], context)).toEqual([]);
    expect(controlOf([midi('program_change', { program: 200 })], context).map((f) => [f.ruleId, f.allowed]))
      .toEqual([['midi_value_out_of_range', { min: 0, max: 199 }]]);
  });

  it('a program whose parameter is in the catalog is accepted (the exception of DS4)', () => {
    const programs = [{ channels: [0], count: 8, parameterId: 'filter.cutoff' }];
    expect(controlOf([midi('program_change', { program: 7 })], contextWithMidi({ ...LISTENS, programs }))).toEqual([]);
  });

  it('play_events: one unavailable event names the path of that event, and each event has its own finding', () => {
    const unheard = cc(8, 0);
    const f = only(events(on(0, 60), cc(1, 0), unheard, bend(8192), off(500, 60)), LISTENS, `${ACTION}/events/2`, unheard);
    expect(f.message).toBe('event 2: the plugin does not listen to controlChange 8 on channel 0.');

    const every = controlOf([events(cc(7, 0), cc(8, 0), bend(0, { channel: 4 }))], contextWithMidi(LISTENS));
    expect(keys(every)).toEqual([0, 1, 2].map((k) => `midi_control_unavailable ${ACTION}/events/${String(k)}`));
  });

  it('a value outside its range is reported beside it: two mistakes, two findings', () => {
    expect(keys(controlOf([midi('control_change', { controller: 8, value: 128 })], contextWithMidi(LISTENS)))).toEqual([
      `midi_control_unavailable ${ACTION}`, `midi_value_out_of_range ${ACTION}/value`,
    ]);
  });

  it('the rule fixture reject.json gives exactly this rule', () => {
    const bytes = loadRuleFixture('midi_control_unavailable').reject ?? new Uint8Array();
    expect(keys(validateDemo(bytes, exampleContext()).report.findings)).toEqual([`midi_control_unavailable ${ACTION}/events/1`]);
  });
});

describe('what is accepted (specs/krate-demo-phase25/spec.md FR-058, FR-059)', () => {
  const allOf = (actions: readonly unknown[]): readonly Finding[] => {
    const { report } = validateDemo(demoBytes(oneSegmentFile(actions)), exampleContext());
    return [...report.findings, ...report.reviewItems];
  };

  // The snapshot holds no flag of a controller's target, so nothing here can depend on whether it is automatable.
  it('a ramp of a controller gives no error, no warning and no review item', () => {
    expect(allOf([
      midi('mod_wheel', { value: 127, rampDurationMs: 500 }), { type: 'wait', durationMs: 1000 },
      midi('mod_wheel', { value: 0, rampDurationMs: 500 }), { type: 'wait', durationMs: 2000 },
    ])).toEqual([]);
  });

  it('a controller movement on the same millisecond as a note-on or a note-off gives no finding', () => {
    expect(allOf([
      events(on(0, 60), { timeMs: 0, type: 'pitchBend', value: 0 }, { timeMs: 500, type: 'pitchBend', value: 8192 }, off(500, 60)),
      { type: 'wait', durationMs: 3000 },
    ])).toEqual([]);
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
      'midi_events_out_of_order', 'midi_value_out_of_range', 'unmatched_note_off',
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
