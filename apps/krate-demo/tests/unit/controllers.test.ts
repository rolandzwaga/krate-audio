// Controller movements as pure calculations (specs/krate-demo-phase25/plan.md sections 3.11 and 3.12; tasks.md T019):
// order, start values, the pedal, how long a note sounds, and the neutral facts behind the rules. All times in ms.

import { describe, expect, it } from 'vitest';

import type { ControllerType } from '../../src/host/midi.ts';
import type { MidiEntry, MidiIndex } from '../../src/validator/catalog.ts';
import { controllerFacts, pedalTargets, resolveControllers, soundsUntil } from '../../src/validator/controllers.ts';
import type { ControllerClear, ControllerFact, ControllerMovement } from '../../src/validator/controllers.ts';

const ALL_CHANNELS = Array.from({ length: 16 }, (_, c) => c);

function entry(
  type: ControllerType, controller: number | undefined, target: number, defaultNumber: number,
  channels: readonly number[] = ALL_CHANNELS,
): MidiEntry {
  return {
    type, ...(controller === undefined ? {} : { controller }), name: `Target ${String(target)}`,
    channels: new Set(channels), default: defaultNumber, target,
  };
}

const PEDAL = entry('controlChange', 64, 1, 0);
const WHEEL = entry('pitchBend', undefined, 2, 8192);
const MOD = entry('controlChange', 1, 3, 0);

function midiOf(...controllers: readonly MidiEntry[]): MidiIndex {
  return { known: true, controllers, programs: [], controllerAt: () => undefined, programsAt: () => undefined };
}
const MIDI = midiOf(PEDAL, WHEEL, MOD);

const at = (action: number, event = -1): string =>
  `/segments/0/actions/${String(action)}${event < 0 ? '' : `/events/${String(event)}`}`;

interface Place { readonly event?: number; readonly channel?: number; readonly rampMs?: number }

function move(action: number, startMs: number, e: MidiEntry, to: number, place: Place = {}): ControllerMovement {
  const eventIndex = place.event ?? -1;
  return {
    path: at(action, eventIndex), actionIndex: action, eventIndex, channel: place.channel ?? 0,
    startMs, endMs: startMs + (place.rampMs ?? 0), to, entry: e,
  };
}
const clear = (action: number, atMs: number): ControllerClear => ({ path: at(action), actionIndex: action, atMs });

const pedalsOf = (movements: readonly ControllerMovement[], midi = MIDI): ReturnType<typeof pedalTargets> =>
  pedalTargets(resolveControllers(movements, []), midi);

/** The end of a note on channel 0 with a release of 2000 ms. */
const sounds = (noteOffMs: number, endMs: number, movements: readonly ControllerMovement[], midi = MIDI): number =>
  soundsUntil(noteOffMs, 0, 2000, endMs, pedalsOf(movements, midi));

function factsOf(
  movements: readonly ControllerMovement[], endMs: number, clears: readonly ControllerClear[] = [],
): readonly ControllerFact[] {
  const controllers = resolveControllers(movements, clears);
  return controllerFacts(controllers, pedalTargets(controllers, MIDI), clears, endMs);
}
/** The facts as text: kind, path, the movement and the other one. */
const lines = (facts: readonly ControllerFact[]): readonly string[] => facts.map((f) =>
  [f.kind, f.path, f.controller.path, ...(f.other === undefined ? [] : [f.other.path])].join(' '));

describe('resolveControllers: order and start values (FR-031, FR-032)', () => {
  it('sorts by time, then action, then event', () => {
    const resolved = resolveControllers([
      move(10, 1000, MOD, 5), move(0, 1000, MOD, 2, { event: 10 }), move(2, 1000, MOD, 4), move(0, 1000, MOD, 1, { event: 9 }),
      move(0, 500, MOD, 3, { event: 11 }), move(11, 0, MOD, 6),
    ], []);
    expect(resolved.map((c) => c.path)).toEqual([at(11), at(0, 11), at(0, 9), at(0, 10), at(2), at(10)]);
  });

  it('carries the entry and the movement, and no controller member for a bend', () => {
    const resolved = resolveControllers([move(3, 100, PEDAL, 127, { channel: 5 }), move(4, 200, WHEEL, 9000, { rampMs: 50 })], []);
    expect(resolved).toEqual([
      { path: at(3), target: 1, type: 'controlChange', controller: 64, channel: 5, startMs: 100, endMs: 100, from: 0, to: 127,
        defaultNumber: 0, name: 'Target 1' },
      { path: at(4), target: 2, type: 'pitchBend', channel: 0, startMs: 200, endMs: 250, from: 8192, to: 9000,
        defaultNumber: 8192, name: 'Target 2' },
    ]);
    expect(resolved[1]).not.toHaveProperty('controller');
  });

  it('starts at the last value of the target, on whatever channel, else at the default', () => {
    const resolved = resolveControllers([
      move(0, 0, WHEEL, 16383, { rampMs: 500 }), move(1, 600, MOD, 40), move(2, 700, WHEEL, 100, { channel: 1 }),
      move(3, 800, WHEEL, 8192),
    ], []);
    expect(resolved.map((c) => c.from)).toEqual([8192, 0, 16383, 100]);
  });

  it('forgets every value at a clear, equal times by file order', () => {
    const from = (movements: readonly ControllerMovement[]): readonly number[] =>
      resolveControllers(movements, [clear(5, 1000)]).map((c) => c.from);
    expect(from([move(0, 0, WHEEL, 9000), move(1, 0, MOD, 7), move(6, 2000, WHEEL, 1), move(7, 2000, MOD, 1)]))
      .toEqual([8192, 0, 8192, 0]);
    // At the clear's own time: action 4 stands before it, action 6 after it.
    expect(from([move(0, 0, MOD, 7), move(4, 1000, MOD, 8), move(6, 1000, MOD, 9), move(7, 1000, MOD, 10)]))
      .toEqual([0, 7, 0, 9]);
  });

  it('converts in proportion between a 7-bit and a 14-bit controller of one target', () => {
    const coarse = entry('controlChange', 1, 9, 0);
    const pressure = entry('channelPressure', undefined, 9, 0);
    const fine = entry('pitchBend', undefined, 9, 0);
    const resolved = resolveControllers([
      move(0, 0, coarse, 127), move(1, 1, fine, 8192), move(2, 2, coarse, 1), move(3, 3, pressure, 64), move(4, 4, fine, 16383),
      move(5, 5, pressure, 0),
    ], []);
    // 8192 * 127 / 16383 = 63.504; 64 * 16383 / 127 = 8256; 7-bit to 7-bit stays.
    expect(resolved.map((c) => c.from)).toEqual([0, 16383, 64, 1, 8256, 127]);
  });
});

describe('pedalTargets: when a pedal is down (FR-032, FR-038)', () => {
  it('finds the targets controller 64 reaches, with those channels only', () => {
    const pedals = pedalsOf([], midiOf(
      entry('controlChange', 64, 1, 0, [0, 1]), entry('controlChange', 66, 1, 0, [2]), WHEEL, entry('controlChange', 64, 7, 0, [3])));
    expect(pedals).toEqual([
      { target: 1, channels: new Set([0, 1]), intervals: [], end: { state: 'up' } },
      { target: 7, channels: new Set([3]), intervals: [], end: { state: 'up' } },
    ]);
  });

  it('is down above half of the largest number, also for a bend on a pedal target', () => {
    const bend = entry('pitchBend', undefined, 1, 0);
    const state = (e: MidiEntry, to: number): string | undefined => pedalsOf([move(0, 0, e, to)], midiOf(PEDAL, bend))[0]?.end.state;
    expect([state(PEDAL, 63), state(PEDAL, 64), state(bend, 8191), state(bend, 8192)]).toEqual(['up', 'down', 'up', 'down']);
  });

  it('gives closed-open intervals and the movement that pressed', () => {
    expect(pedalsOf([
      move(0, 100, PEDAL, 127), move(1, 200, PEDAL, 90), move(2, 300, PEDAL, 0), move(3, 400, PEDAL, 10), move(4, 500, PEDAL, 64),
    ])[0]).toMatchObject({
      intervals: [{ downMs: 100, upMs: 300, pressedBy: at(0) }, { downMs: 500, upMs: null, pressedBy: at(4) }],
      end: { state: 'down' },
    });
  });

  it('a ramp from or to down is down from its start, and has the state of its target from its end', () => {
    expect(pedalsOf([move(0, 100, PEDAL, 127, { rampMs: 400 }), move(1, 1000, PEDAL, 0, { rampMs: 500 })])[0]).toMatchObject({
      intervals: [{ downMs: 100, upMs: 1500, pressedBy: at(0) }], end: { state: 'up' },
    });
    expect(pedalsOf([move(0, 100, PEDAL, 63, { rampMs: 400 })])[0]).toMatchObject({ intervals: [], end: { state: 'up' } });
  });

  it('a press at the end of a ramp to up counts as never lifted', () => {
    expect(pedalsOf([
      move(0, 0, PEDAL, 127), move(1, 1000, PEDAL, 0, { rampMs: 500 }), move(2, 1500, PEDAL, 127), move(3, 2000, PEDAL, 0),
    ])[0]).toMatchObject({ intervals: [{ downMs: 0, upMs: 2000 }], end: { state: 'up' } });
  });
});

describe('soundsUntil (FR-038)', () => {
  const down = move(0, 0, PEDAL, 127);
  const press = (action: number, ms: number): ControllerMovement => move(action, ms, PEDAL, 127);
  const lift = (action: number, ms: number): ControllerMovement => move(action, ms, PEDAL, 0);

  it('is the note-off plus the release without a pedal that is down', () => {
    expect(sounds(1000, 9000, [])).toBe(3000);
    expect(sounds(1000, 9000, [press(0, 1001), lift(1, 3000)])).toBe(3000);
    expect(sounds(3000, 9000, [down, lift(1, 3000)])).toBe(5000);
  });

  it('is the lift plus the release for a held note, the end of the segment for a pedal that never goes up', () => {
    expect(sounds(1000, 9000, [down, lift(1, 3000)])).toBe(5000);
    expect(sounds(2999, 9000, [down, lift(1, 3000)])).toBe(5000);
    expect(sounds(1000, 9000, [down])).toBe(9000);
    expect(sounds(1000, 1500, [down])).toBe(1500);
  });

  it('counts a note-off at the moment of the press as held', () => {
    expect(sounds(1000, 9000, [press(0, 1000), lift(1, 3000)])).toBe(5000);
  });

  it('a press and a lift at one time in the middle never lift it, in both file orders', () => {
    expect(sounds(1000, 9000, [down, lift(1, 3000), press(2, 3000), lift(3, 4000)])).toBe(6000);
    expect(sounds(1000, 9000, [down, press(1, 3000), lift(2, 3000), lift(3, 4000)])).toBe(6000);
  });

  it('C3: (press, lift) as the last group holds to the later of the end of the segment and the lift plus the release', () => {
    const movements = [down, press(1, 3000), lift(2, 3000)];
    expect(pedalsOf(movements)[0]).toMatchObject({
      intervals: [{ downMs: 0, upMs: null }], end: { state: 'lifted_in_group', atMs: 3000 },
    });
    expect(sounds(1000, 6000, movements)).toBe(6000);
    expect(sounds(1000, 4000, movements)).toBe(5000);
    expect(sounds(3500, 4000, movements)).toBe(5500); // the release starts at the later note-off
    expect(factsOf(movements, 6000)).toEqual([]);
    expect(factsOf(movements, 4000)).toEqual([]);
  });

  it('C3: (lift, press) as the last group is a pedal that never goes up, pressed by the press', () => {
    const movements = [down, lift(1, 3000), press(2, 3000)];
    expect(sounds(1000, 6000, movements)).toBe(6000);
    expect(sounds(1000, 4000, movements)).toBe(4000);
    expect(lines(factsOf(movements, 6000))).toEqual([`pedal_down_at_end ${at(2)} ${at(2)}`]);
  });

  it('orders one group by the file, also the end of a ramp that started earlier', () => {
    expect(pedalsOf([move(0, 3000, PEDAL, 127, { event: 2 }), move(1, 1000, PEDAL, 0, { rampMs: 2000 })])[0]?.end)
      .toEqual({ state: 'lifted_in_group', atMs: 3000 });
    expect(pedalsOf([move(0, 1000, PEDAL, 0, { rampMs: 2000 }), press(1, 3000)])[0]?.end).toEqual({ state: 'down' });
  });

  it('takes the latest of two pedal targets', () => {
    const other = entry('controlChange', 64, 7, 0, [0]);
    const midi = midiOf(PEDAL, other);
    const pressOther = move(2, 500, other, 127);
    const liftOther = move(3, 4000, other, 0);
    expect(sounds(1000, 9000, [down, lift(1, 3000), pressOther, liftOther], midi)).toBe(6000);
    expect(sounds(1000, 9000, [down, lift(1, 4500), pressOther, liftOther], midi)).toBe(6500);
    expect(sounds(1000, 9000, [down, lift(1, 3000), pressOther], midi)).toBe(9000);
  });

  it('a pedal pressed on another channel holds the note only when they share the target', () => {
    const onChannel1 = (e: MidiEntry): readonly ControllerMovement[] =>
      [move(0, 0, e, 127, { channel: 1 }), move(1, 3000, e, 0, { channel: 1 })];
    expect(sounds(1000, 9000, onChannel1(PEDAL))).toBe(5000);
    const own = entry('controlChange', 64, 8, 0, [1]);
    expect(sounds(1000, 9000, onChannel1(own), midiOf(entry('controlChange', 64, 1, 0, [0]), own))).toBe(3000);
  });
});

describe('controllerFacts', () => {
  it('is empty when every target is back at its default, on whatever channel', () => {
    expect(factsOf([
      move(0, 0, PEDAL, 127), move(1, 0, WHEEL, 16383), move(2, 500, WHEEL, 8192, { channel: 1, rampMs: 500 }), move(3, 1000, PEDAL, 0),
    ], 1000, [clear(4, 1000)])).toEqual([]);
  });

  it('pedal_down_at_end names the press, away_at_end the last movement, and never both', () => {
    const facts = factsOf([
      move(0, 0, PEDAL, 127), move(1, 100, PEDAL, 100), move(2, 200, WHEEL, 9000), move(3, 300, WHEEL, 9001),
    ], 1000);
    expect([...lines(facts)].sort()).toEqual([`away_at_end ${at(3)} ${at(3)}`, `pedal_down_at_end ${at(0)} ${at(0)}`]);
    expect(facts.find((f) => f.kind === 'away_at_end')?.controller).toMatchObject({ to: 9001, defaultNumber: 8192, target: 2 });
    // A pedal that is up, but not at its default.
    expect(lines(factsOf([move(0, 0, PEDAL, 127), move(1, 100, PEDAL, 30)], 1000))).toEqual([`away_at_end ${at(1)} ${at(1)}`]);
  });

  it('past_end is a movement that ends after the segment', () => {
    const ramp = (rampMs: number): readonly ControllerMovement[] => [move(0, 0, MOD, 9), move(1, 500, MOD, 0, { rampMs })];
    expect(lines(factsOf(ramp(501), 1000))).toEqual([`past_end ${at(1)} ${at(1)}`]);
    expect(factsOf(ramp(500), 1000)).toEqual([]);
    expect(lines(factsOf([move(0, 1001, MOD, 0, { event: 3 })], 1000))).toEqual([`past_end ${at(0, 3)} ${at(0, 3)}`]);
  });

  it('overlap: an instant movement and a ramp, in both file orders (C2)', () => {
    const rampFirst = (ms: number): readonly string[] =>
      lines(factsOf([move(0, 500, MOD, 0, { rampMs: 1000 }), move(1, ms, MOD, 0)], 9000));
    const instant = [`overlap ${at(1)} ${at(1)} ${at(0)}`];
    expect([499, 500, 501, 1499, 1500].map(rampFirst)).toEqual([[], instant, instant, instant, []]);

    // The event of action 0 stands before the ramp of action 1: at the ramp's start it is no contradiction.
    const eventFirst = (ms: number): readonly string[] =>
      lines(factsOf([move(0, ms, MOD, 0, { event: 0 }), move(1, 500, MOD, 0, { rampMs: 1000 })], 9000));
    const ramp = [`overlap ${at(1)} ${at(1)} ${at(0, 0)}`];
    expect([499, 500, 501, 1499, 1500].map(eventFirst)).toEqual([[], [], ramp, ramp, []]);
  });

  it('overlap: two ramps of one target, not of two targets, and not end to start', () => {
    const second = (startMs: number, e: MidiEntry): readonly string[] =>
      lines(factsOf([move(0, 500, MOD, 0, { rampMs: 1000 }), move(1, startMs, e, e.default, { rampMs: 100, channel: 3 })], 9000));
    const found = [`overlap ${at(1)} ${at(1)} ${at(0)}`];
    expect([second(500, MOD), second(1499, MOD), second(1500, MOD), second(1000, WHEEL)]).toEqual([found, found, [], []]);
    // Two instant movements at one time never contradict each other.
    expect(factsOf([move(0, 500, MOD, 1), move(1, 500, MOD, 0)], 9000)).toEqual([]);
  });

  it('ramp_at_clear: a ramp that runs at the clear, equal starts by file order', () => {
    const ramp = (action: number, startMs: number): readonly string[] =>
      lines(factsOf([move(action, startMs, MOD, 0, { rampMs: 500 })], 9000, [clear(5, 1000)]));
    const running = [`ramp_at_clear ${at(5)} ${at(4)}`];
    expect([ramp(4, 500), ramp(4, 501), ramp(4, 1000), ramp(6, 1000)]).toEqual([[], running, running, []]);
  });

  it('away_at_clear: a target away from its default, one fact per clear and target', () => {
    const away = [
      move(0, 0, PEDAL, 127), move(1, 0, WHEEL, 9000), move(2, 0, MOD, 0), move(8, 3000, PEDAL, 0), move(9, 3000, WHEEL, 8192),
    ];
    expect(lines(factsOf(away, 9000, [clear(5, 1000), clear(6, 2000)]))).toEqual([
      `away_at_clear ${at(5)} ${at(0)}`, `away_at_clear ${at(5)} ${at(1)}`,
      `away_at_clear ${at(6)} ${at(0)}`, `away_at_clear ${at(6)} ${at(1)}`,
    ]);
  });

  it('away_at_clear: a return at the time of the clear counts only when it stands before it in the file', () => {
    const back = (action: number): readonly string[] =>
      lines(factsOf([move(0, 0, WHEEL, 9000), move(action, 1000, WHEEL, 8192)], 9000, [clear(5, 1000)]));
    expect(back(4)).toEqual([]);
    expect(back(6)).toEqual([`away_at_clear ${at(5)} ${at(0)}`]);
    // A ramp back that ends at the clear is back.
    expect(factsOf([move(0, 0, WHEEL, 9000), move(1, 500, WHEEL, 8192, { rampMs: 500 })], 9000, [clear(5, 1000)])).toEqual([]);
  });

  it('a target whose ramp still runs at the clear gives ramp_at_clear alone', () => {
    expect(lines(factsOf([move(0, 0, WHEEL, 9000), move(1, 600, WHEEL, 8192, { rampMs: 500 })], 9000, [clear(5, 1000)])))
      .toEqual([`ramp_at_clear ${at(5)} ${at(1)}`]);
  });
});
