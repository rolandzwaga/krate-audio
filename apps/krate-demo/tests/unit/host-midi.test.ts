// SC-008 (TS half) and FR-105: MIDI forms to note entries in samples (specs/krate-demo-phase5/spec.md DS10, FR-105,
// SC-008; plan.md section 3.21 `midi.ts` and section 7.3 row "SC-008 TS, FR-105"; tasks.md T035). Every expected sample
// is a literal computed by hand as llround(ms * sampleRate / 1000). Expected red until T061 (midi.ts) and T062
// (errors.ts). The controller and program entries are Phase 25's: SC-007, FR-006 and FR-012 of
// specs/krate-demo-phase25/spec.md (its plan.md section 3.7; tasks.md T016).

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { HostAdapterError, type HostErrorName } from '../../src/host/errors.ts';
import { expandMidi, isNoteEntry, type MidiEvent, type MidiForm } from '../../src/host/midi.ts';
import type { WireMidiEntry, WireNoteEntry } from '../../src/host/protocol.ts';
import { rampPoints } from '../../src/host/transitions.ts';

/** The checked-in oracle T028 writes and the Catch2 `KrateDemoHost_DeliversNotes` uploads; read only, never written. */
const MIDI_EXPECTED = fileURLToPath(new URL('../../host/tests/data/midi-expected.json', import.meta.url));

interface MidiExpectedFile {
  readonly schemaVersion: number;
  readonly sampleRate: number;
  readonly forms: readonly MidiForm[];
  readonly entries: readonly WireNoteEntry[];
}

type Row = readonly [kind: 'noteOn' | 'noteOff', note: number, sample: number];

/** Every entry must be a note: a controller or program entry fails the case. */
function rows(entries: readonly WireMidiEntry[]): Row[] {
  return entries.map((e) => {
    if (!isNoteEntry(e)) throw new Error(`a ${e.kind} entry among the notes`);
    return [e.kind, e.note, Number(e.sample)] as const;
  });
}

function on(timeMs: number, note: number, velocity = 100): { readonly kind: 'event'; readonly event: MidiEvent } {
  return { kind: 'event', event: { timeMs, type: 'noteOn', channel: 0, note, velocity } };
}

function off(timeMs: number, note: number): { readonly kind: 'event'; readonly event: MidiEvent } {
  return { kind: 'event', event: { timeMs, type: 'noteOff', channel: 0, note } };
}

/** Runs `run`, which must throw a HostAdapterError named `name` whose message names every fragment. */
function expectRejection(run: () => unknown, name: HostErrorName, fragments: readonly RegExp[]): void {
  let caught: unknown = undefined;
  let returned: unknown = undefined;
  try {
    returned = run();
  } catch (error: unknown) {
    caught = error;
  }
  expect(returned, 'a rejected expansion returns no entries').toBeUndefined();
  expect(caught).toBeInstanceOf(HostAdapterError);
  const error = caught as HostAdapterError;
  expect(error.name_).toBe(name);
  for (const fragment of fragments) expect(error.message).toMatch(fragment);
}

describe('SC-008 note placement: noteOn at llround(T * sr / 1000), noteOff at llround((T + D) * sr / 1000)', () => {
  // [sampleRate, T, D, noteOn sample, noteOff sample]
  const cases: readonly (readonly [number, number, number, number, number])[] = [
    [44100, 0, 1, 0, 44], // 44.1 -> 44
    [44100, 0, 250, 0, 11025],
    [44100, 0, 1000, 0, 44100],
    [44100, 333, 1, 14685, 14729], // 14685.3 -> 14685; 334 ms = 14729.4 -> 14729
    [44100, 333, 250, 14685, 25710], // 583 ms = 25710.3 -> 25710
    [44100, 333, 1000, 14685, 58785], // 1333 ms = 58785.3 -> 58785
    [48000, 0, 1, 0, 48],
    [48000, 0, 250, 0, 12000],
    [48000, 0, 1000, 0, 48000],
    [48000, 333, 1, 15984, 16032],
    [48000, 333, 250, 15984, 27984],
    [48000, 333, 1000, 15984, 63984],
  ];

  for (const [sampleRate, atMs, durationMs, onSample, offSample] of cases) {
    it(`at ${String(sampleRate)} Hz, T ${String(atMs)} ms, D ${String(durationMs)} ms`, () => {
      const entries = expandMidi([{ kind: 'note', atMs, note: 60, velocity: 100, durationMs }], { sampleRate });

      expect(rows(entries)).toEqual([
        ['noteOn', 60, onSample],
        ['noteOff', 60, offSample],
      ]);
      expect(entries[0]).toMatchObject({ kind: 'noteOn', channel: 0, note: 60, velocity: 100 });
      expect(entries[1]).toMatchObject({ kind: 'noteOff', channel: 0, note: 60 });
    });
  }

  it('rounds to nearest, never truncates: 5 ms at 44.1 kHz is 220.5 -> 221, 7 ms is 308.7 -> 309', () => {
    const entries = expandMidi([{ kind: 'note', atMs: 5, note: 64, velocity: 1, durationMs: 2, channel: 15 }], {
      sampleRate: 44100,
    });

    expect(rows(entries)).toEqual([
      ['noteOn', 64, 221],
      ['noteOff', 64, 309],
    ]);
    expect(entries[0]).toMatchObject({ channel: 15, velocity: 1 });
    expect(entries[1]).toMatchObject({ channel: 15 });
  });

  it('puts every note of a chord on one sample, in the order the chord names them', () => {
    const entries = expandMidi(
      [{ kind: 'chord', atMs: 333, notes: [60, 64, 67], velocity: 127, durationMs: 250 }],
      { sampleRate: 44100 },
    );

    const ons = rows(entries.filter((e) => e.kind === 'noteOn'));
    const offs = rows(entries.filter((e) => e.kind === 'noteOff'));
    expect(ons).toEqual([
      ['noteOn', 60, 14685],
      ['noteOn', 64, 14685],
      ['noteOn', 67, 14685],
    ]);
    expect(offs.map(([, note]) => note).sort((a, b) => a - b)).toEqual([60, 64, 67]);
    for (const [, , sample] of offs) expect(sample).toBe(25710);
    for (const e of entries.filter(isNoteEntry).filter((x) => x.kind === 'noteOn')) expect(e.velocity).toBe(127);
  });
});

describe('SC-008 waits: a wait of W ms emits no entry and moves every later event to exactly llround((t + W) * sr / 1000)', () => {
  // The sequence starts at T: noteOn 60 at +0, [wait W], noteOff 60 at +7, noteOn 62 at +11, noteOff 62 at +250 (each
  // event's timeMs is relative to the millisecond cursor). Without the wait the four events sit at t = T, T + 7,
  // T + 11, T + 250; with it the last three sit at t + W.
  // [sampleRate, T, W, samples without the wait, samples with the wait]
  const cases: readonly (readonly [number, number, number, readonly number[], readonly number[]])[] = [
    [44100, 0, 1, [0, 309, 485, 11025], [0, 353, 529, 11069]], // 12 ms = 529.2; 8 ms = 352.8 -> 353
    [44100, 0, 500, [0, 309, 485, 11025], [0, 22359, 22535, 33075]], // 507 ms = 22358.7 -> 22359
    [44100, 333, 1, [14685, 14994, 15170, 25710], [14685, 15038, 15215, 25754]], // 345 ms = 15214.5 -> 15215
    [44100, 333, 500, [14685, 14994, 15170, 25710], [14685, 37044, 37220, 47760]],
    [48000, 0, 1, [0, 336, 528, 12000], [0, 384, 576, 12048]],
    [48000, 0, 500, [0, 336, 528, 12000], [0, 24336, 24528, 36000]],
    [48000, 333, 1, [15984, 16320, 16512, 27984], [15984, 16368, 16560, 28032]],
    [48000, 333, 500, [15984, 16320, 16512, 27984], [15984, 40320, 40512, 51984]],
  ];

  for (const [sampleRate, atMs, waitMs, without, withWait] of cases) {
    it(`at ${String(sampleRate)} Hz, T ${String(atMs)} ms, W ${String(waitMs)} ms`, () => {
      const plain = expandMidi(
        [{ kind: 'sequence', atMs, steps: [on(0, 60), off(7, 60), on(11, 62), off(250, 62)] }],
        { sampleRate },
      );
      const waited = expandMidi(
        [{ kind: 'sequence', atMs, steps: [on(0, 60), { kind: 'wait', durationMs: waitMs }, off(7, 60), on(11, 62), off(250, 62)] }],
        { sampleRate },
      );

      const kinds = ['noteOn', 'noteOff', 'noteOn', 'noteOff'] as const;
      const notes = [60, 60, 62, 62] as const;
      expect(rows(plain)).toEqual(kinds.map((k, i) => [k, notes[i], without[i]]));
      expect(rows(waited), 'the wait adds no entry').toEqual(kinds.map((k, i) => [k, notes[i], withWait[i]]));
    });
  }

  it('rounds once per event, so ten 1 ms waits at 44.1 kHz move an event by 441 samples, not 10 x 44', () => {
    const tenWaits = Array.from({ length: 10 }, () => ({ kind: 'wait', durationMs: 1 }) as const);
    const entries = expandMidi(
      [{ kind: 'sequence', atMs: 333, steps: [...tenWaits, on(0, 60), off(250, 60)] }],
      { sampleRate: 44100 },
    );

    // 343 ms = 15126.3 -> 15126 (per-wait rounding would give 14685 + 440 = 15125); 593 ms = 26151.3 -> 26151.
    expect(rows(entries)).toEqual([
      ['noteOn', 60, 15126],
      ['noteOff', 60, 26151],
    ]);
  });

  it('a wait form on its own emits no entry', () => {
    expect(expandMidi([{ kind: 'wait', durationMs: 500 }], { sampleRate: 48000 })).toEqual([]);
  });
});

describe('SC-008 oracle: expandMidi(forms) produces the entries the Catch2 DeliversNotes uploads', () => {
  it('deep-equals the entries of host/tests/data/midi-expected.json', () => {
    const file = JSON.parse(fs.readFileSync(MIDI_EXPECTED, 'utf8')) as MidiExpectedFile;

    expect(file.schemaVersion).toBe(1);
    expect(file.forms.length).toBeGreaterThan(0);
    expect(file.entries.length).toBeGreaterThan(0);
    expect(expandMidi(file.forms, { sampleRate: file.sampleRate })).toEqual(file.entries);
  });
});

describe('FR-105 rejections: each throws before any entry is produced, naming the form index and step', () => {
  // A valid form first, so a rejection of form 2 proves nothing partial is returned.
  const valid: MidiForm = { kind: 'note', atMs: 0, note: 60, velocity: 100, durationMs: 250 };
  const filler: MidiForm = { kind: 'wait', durationMs: 1 };
  const options = { sampleRate: 48000 } as const;

  function sequenceWithBadStep(event: MidiEvent): MidiForm {
    return {
      kind: 'sequence',
      atMs: 0,
      steps: [on(0, 60), off(10, 60), { kind: 'wait', durationMs: 5 }, { kind: 'event', event }, on(20, 62), off(30, 62)],
    };
  }

  // [what is wrong, the event, the field the message names]
  const badControllers: readonly (readonly [string, MidiEvent, RegExp])[] = [
    ['a controlChange without controller', { timeMs: 0, type: 'controlChange', value: 64 }, /controller undefined/],
    ['a controlChange without value', { timeMs: 0, type: 'controlChange', controller: 1 }, /value undefined/],
    ['controller -1', { timeMs: 0, type: 'controlChange', controller: -1, value: 64 }, /controller -1 /],
    ['controller 128', { timeMs: 0, type: 'controlChange', controller: 128, value: 64 }, /controller 128 /],
    ['a controlChange value of -1', { timeMs: 0, type: 'controlChange', controller: 1, value: -1 }, /value -1 /],
    ['a controlChange value of 128', { timeMs: 0, type: 'controlChange', controller: 1, value: 128 }, /value 128 /],
    ['a controlChange value of 1.5', { timeMs: 0, type: 'controlChange', controller: 1, value: 1.5 }, /value 1\.5 /],
    ['a controlChange on channel 16', { timeMs: 0, type: 'controlChange', channel: 16, controller: 1, value: 64 }, /channel 16 /],
    ['a pitchBend without value', { timeMs: 0, type: 'pitchBend' }, /value undefined/],
    ['a pitchBend value of -1', { timeMs: 0, type: 'pitchBend', value: -1 }, /value -1 /],
    ['a pitchBend value of 16384', { timeMs: 0, type: 'pitchBend', value: 16384 }, /value 16384 /],
    ['a pitchBend on channel -1', { timeMs: 0, type: 'pitchBend', channel: -1, value: 8192 }, /channel -1 /],
  ];
  for (const [what, event, field] of badControllers) {
    it(`refuses ${what} in play_events with value_out_of_range`, () => {
      expectRejection(
        () => expandMidi([valid, filler, sequenceWithBadStep(event)], options),
        'value_out_of_range',
        [/\b2\b/, /\b3\b/, field],
      );
    });
  }

  // [what is wrong, the form, the field the message names]
  const badForms: readonly (readonly [string, MidiForm, RegExp])[] = [
    ['a controlChange without controller', { kind: 'control', atMs: 0, type: 'controlChange', value: 64 }, /controller undefined/],
    ['controller 128', { kind: 'control', atMs: 0, type: 'controlChange', controller: 128, value: 64 }, /controller 128 /],
    ['a controlChange value of 128', { kind: 'control', atMs: 0, type: 'controlChange', controller: 1, value: 128 }, /value 128 /],
    ['a pitchBend value of 16384', { kind: 'control', atMs: 0, type: 'pitchBend', value: 16384 }, /value 16384 /],
    ['a channelPressure value of 128', { kind: 'control', atMs: 0, type: 'channelPressure', value: 128 }, /value 128 /],
    ['a control on channel 16', { kind: 'control', atMs: 0, type: 'channelPressure', value: 1, channel: 16 }, /channel 16 /],
    ['a ramp from 128',
      { kind: 'control', atMs: 0, type: 'controlChange', controller: 1, value: 0, ramp: { from: 128, durationMs: 100 } },
      /ramp\.from 128 /],
    ['a ramp from 0.5',
      { kind: 'control', atMs: 0, type: 'pitchBend', value: 0, ramp: { from: 0.5, durationMs: 100 } }, /ramp\.from 0\.5 /],
    ['program -1', { kind: 'program', atMs: 0, program: -1 }, /program -1 /],
    ['program 0.5', { kind: 'program', atMs: 0, program: 0.5 }, /program 0\.5 /],
    ['a program on channel 16', { kind: 'program', atMs: 0, program: 0, channel: 16 }, /channel 16 /],
  ];
  for (const [what, form, field] of badForms) {
    it(`refuses a form with ${what} with value_out_of_range`, () => {
      expectRejection(
        () => expandMidi([valid, filler, form], { ...options, blockSize: 256 }), 'value_out_of_range', [/\b2\b/, field]);
    });
  }

  it('refuses a noteOn with velocity 0 with value_out_of_range', () => {
    expectRejection(
      () => expandMidi([valid, filler, sequenceWithBadStep({ timeMs: 0, type: 'noteOn', channel: 0, note: 64, velocity: 0 })], options),
      'value_out_of_range',
      [/\b2\b/, /\b3\b/],
    );
    expectRejection(
      () => expandMidi([valid, filler, { kind: 'note', atMs: 0, note: 64, velocity: 0, durationMs: 10 }], options),
      'value_out_of_range',
      [/\b2\b/],
    );
  });

  it('refuses channel 16 with value_out_of_range', () => {
    expectRejection(
      () => expandMidi([valid, filler, { kind: 'note', atMs: 0, note: 64, velocity: 100, durationMs: 10, channel: 16 }], options),
      'value_out_of_range',
      [/\b2\b/],
    );
  });

  it('refuses note 128 with value_out_of_range', () => {
    expectRejection(
      () => expandMidi([valid, filler, { kind: 'chord', atMs: 0, notes: [60, 128], velocity: 100, durationMs: 10 }], options),
      'value_out_of_range',
      [/\b2\b/],
    );
  });

  it('refuses velocity 128 with value_out_of_range', () => {
    expectRejection(
      () => expandMidi([valid, filler, { kind: 'note', atMs: 0, note: 64, velocity: 128, durationMs: 10 }], options),
      'value_out_of_range',
      [/\b2\b/],
    );
    expectRejection(
      () => expandMidi([valid, filler, sequenceWithBadStep({ timeMs: 0, type: 'noteOff', channel: 0, note: 64, velocity: 128 })], options),
      'value_out_of_range',
      [/\b2\b/, /\b3\b/],
    );
  });

  it('refuses a sequence noteOn with no later noteOff of the same channel and note with missing_note_off', () => {
    // Step 1 is a noteOn of 64 on channel 0; the only noteOff of 64 comes earlier (step 0), the later ones are another
    // note (step 2) and another channel (step 3).
    const unmatched: MidiForm = {
      kind: 'sequence',
      atMs: 0,
      steps: [
        { kind: 'event', event: { timeMs: 0, type: 'noteOff', channel: 0, note: 64 } },
        { kind: 'event', event: { timeMs: 5, type: 'noteOn', channel: 0, note: 64, velocity: 100 } },
        { kind: 'event', event: { timeMs: 10, type: 'noteOff', channel: 0, note: 65 } },
        { kind: 'event', event: { timeMs: 15, type: 'noteOff', channel: 1, note: 64 } },
      ],
    };

    expectRejection(() => expandMidi([valid, filler, unmatched], options), 'missing_note_off', [/\b2\b/, /\b1\b/]);
  });
});

describe('SC-007 controller ramps: whole MIDI numbers on the points of rampPoints (FR-012, DS9)', () => {
  const blockSizes = [32, 256, 480, 4096] as const; // those of SC-001
  // [atMs, durationMs, start sample at 44.1 kHz, end sample at 44.1 kHz]: each time rounded once, like a note's.
  const times: readonly (readonly [number, number, number, number])[] = [
    [0, 10, 0, 441],
    [0, 333, 0, 14685],
    [0, 60000, 0, 2646000],
    [333, 10, 14685, 15126],
    [333, 333, 14685, 29371], // 666 ms = 29370.6 -> 29371
    [333, 60000, 14685, 2660685],
  ];
  const targets = [
    { name: 'a bend up', type: 'pitchBend', number: {}, from: 8192, value: 16383, max: 16383 },
    { name: 'a wheel down', type: 'controlChange', number: { controller: 1 }, from: 127, value: 0, max: 127 },
    { name: 'a pressure of one step', type: 'channelPressure', number: {}, from: 0, value: 1, max: 127 },
    { name: 'a bend that stays', type: 'pitchBend', number: {}, from: 8192, value: 8192, max: 16383 },
  ] as const;

  for (const { name, type, number, from, value, max } of targets) {
    for (const [atMs, durationMs, start, end] of times) {
      it(`${name}, at ${String(atMs)} ms for ${String(durationMs)} ms`, () => {
        for (const blockSize of blockSizes) {
          const entries = expandMidi(
            [{ kind: 'control', atMs, channel: 3, type, ...number, value, ramp: { from, durationMs } }],
            { sampleRate: 44100, blockSize },
          );

          const all = rampPoints(start, from, value, end - start, blockSize)
            .map((p) => ({ sample: p.sample, value: Math.round(p.value) }));
          const kept = all.filter((p, i) => i === 0 || i === all.length - 1 || p.value !== all[i - 1]?.value);
          expect(entries, `block size ${String(blockSize)}`).toEqual(
            kept.map((p) => ({ ...p, kind: type, channel: 3, ...number })));

          const values = entries.map((e) => ('value' in e ? e.value : -1));
          expect(values.every((v) => Number.isInteger(v) && v >= 0 && v <= max)).toBe(true);
          expect(entries[0]).toMatchObject({ sample: start, value: from });
          expect(entries.at(-1)).toMatchObject({ sample: end, value });
          expect(values.slice(0, -1).some((v, i) => i > 0 && v === values[i - 1])).toBe(false);
        }
      });
    }
  }

  it('leaves out an equal neighbour and always keeps the end point', () => {
    // 10 ms at 48 kHz is 480 samples, step 64: 0, 0.13, 0.27, 0.4, 0.53 (at 256), 0.67, 0.8, 0.93, then 1 at 480.
    expect(expandMidi([{ kind: 'control', atMs: 0, type: 'channelPressure', value: 1, ramp: { from: 0, durationMs: 10 } }],
      { sampleRate: 48000, blockSize: 256 })).toEqual([
      { sample: 0, kind: 'channelPressure', channel: 0, value: 0 },
      { sample: 256, kind: 'channelPressure', channel: 0, value: 1 },
      { sample: 480, kind: 'channelPressure', channel: 0, value: 1 },
    ]);
  });

  it('a ramp without blockSize is a RangeError; a set without blockSize is not', () => {
    const set = { kind: 'control', atMs: 0, type: 'pitchBend', value: 0 } as const;
    expect(() => expandMidi([{ ...set, ramp: { from: 8192, durationMs: 100 } }], { sampleRate: 48000 })).toThrow(RangeError);
    expect(expandMidi([set], { sampleRate: 48000 })).toEqual([{ sample: 0, kind: 'pitchBend', channel: 0, value: 0 }]);
  });

  it('a movement at the time a ramp ends comes after the ramp, wherever the ramp starts', () => {
    for (let atMs = 0; atMs < 50; atMs++) {
      const entries = expandMidi([
        { kind: 'control', atMs, type: 'pitchBend', value: 16383, ramp: { from: 8192, durationMs: 333 } },
        { kind: 'control', atMs: atMs + 333, type: 'pitchBend', value: 8192 },
      ], { sampleRate: 44100, blockSize: 256 });
      expect(entries.at(-1), `at ${String(atMs)} ms`).toMatchObject({ value: 8192 });
    }
  });
});

describe('FR-012 sets, programs and the two event types', () => {
  it('a control form of each type and a program: one entry each, channel 0 when absent, moved by a wait', () => {
    expect(expandMidi([
      { kind: 'control', atMs: 5, type: 'controlChange', controller: 127, value: 127 },
      { kind: 'wait', durationMs: 333 },
      { kind: 'control', atMs: 0, type: 'pitchBend', value: 16383, channel: 15 },
      { kind: 'control', atMs: 1, type: 'channelPressure', value: 0 },
      { kind: 'program', atMs: 2, program: 127, channel: 9 },
      { kind: 'program', atMs: 3, program: 0 },
    ], { sampleRate: 44100 })).toEqual([
      { sample: 221, kind: 'controlChange', channel: 0, controller: 127, value: 127 }, // 220.5
      { sample: 14685, kind: 'pitchBend', channel: 15, value: 16383 }, // 14685.3
      { sample: 14729, kind: 'channelPressure', channel: 0, value: 0 }, // 14729.4
      { sample: 14774, kind: 'programChange', channel: 9, program: 127 }, // 14773.5
      { sample: 14818, kind: 'programChange', channel: 0, program: 0 }, // 14817.6
    ]);
  });

  it('a program has no upper limit here: the count of the plugin is the limit, and may be above 128 (FR-005, FR-016)', () => {
    for (const program of [128, 150, 16384]) {
      expect(expandMidi([{ kind: 'program', atMs: 0, program }], { sampleRate: 48000 }))
        .toEqual([{ sample: 0, kind: 'programChange', channel: 0, program }]);
    }
  });

  it('play_events takes controlChange and pitchBend, and pairs the note-ons with note-offs only', () => {
    const steps = [
      on(0, 60),
      { kind: 'event', event: { timeMs: 5, type: 'controlChange', controller: 60, value: 0 } },
      { kind: 'wait', durationMs: 10 },
      { kind: 'event', event: { timeMs: 5, type: 'pitchBend', channel: 2, value: 0 } },
    ] as const;
    expect(expandMidi([{ kind: 'sequence', atMs: 0, steps: [...steps, off(10, 60)] }], { sampleRate: 48000 })).toEqual([
      { sample: 0, kind: 'noteOn', channel: 0, note: 60, velocity: 100 },
      { sample: 240, kind: 'controlChange', channel: 0, controller: 60, value: 0 },
      { sample: 720, kind: 'pitchBend', channel: 2, value: 0 },
      { sample: 960, kind: 'noteOff', channel: 0, note: 60 },
    ]);
    expectRejection(
      () => expandMidi([{ kind: 'sequence', atMs: 0, steps }], { sampleRate: 48000 }), 'missing_note_off', [/form 0 step 0/]);
  });
});

describe('FR-006 order: entries of one sample keep their form order', () => {
  it('two controller forms of one target at one time stay in form order, whichever value comes first', () => {
    const set = (value: number): MidiForm => ({ kind: 'control', atMs: 100, type: 'controlChange', controller: 64, value });
    const earlier: MidiForm = { kind: 'program', atMs: 0, program: 1 };
    for (const [first, second] of [[127, 0], [0, 127]] as const) {
      const entries = expandMidi([set(first), set(second), earlier], { sampleRate: 48000 });
      expect(entries.map((e) => ('value' in e ? e.value : e.kind))).toEqual(['programChange', first, second]);
    }
  });
});
