// DS11, FR-031, FR-061, SC-012 (loader and repo patterns), SC-010 (pattern): the MIDI pattern loader and the
// repo's pattern library (specs/krate-demo-phase6/plan.md sections 3.8 and 3.21, section 7.2 row
// `metadata-patterns.test.ts`; tasks.md T021). The rejecting cases write one file each into a per-test temp directory.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { expandMidi } from '../../src/host/midi.ts';
import { MetadataError, type MetadataErrorName } from '../../src/metadata/errors.ts';
import { DEFAULT_PATTERN_DIR, loadPatterns } from '../../src/metadata/patterns.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const ID = 'pattern.low_pulse';

type Event = Readonly<Record<string, unknown>>;

const on = (timeMs: number, note = 36): Event => ({ timeMs, type: 'noteOn', channel: 0, note, velocity: 100 });
const off = (timeMs: number, note = 36): Event => ({ timeMs, type: 'noteOff', channel: 0, note });

function pattern(events: readonly Event[], extra: Readonly<Record<string, unknown>> = {}): Record<string, unknown> {
  return {
    schemaVersion: 1,
    id: ID,
    name: 'Low pulse',
    description: 'Short notes on one low pitch.',
    durationMs: 1000,
    events,
    ...extra,
  };
}

function caught(run: () => unknown): MetadataError {
  try {
    run();
  } catch (error) {
    expect(error).toBeInstanceOf(MetadataError);
    return error as MetadataError;
  }
  throw new Error('expected a MetadataError, nothing was thrown');
}

function expectRefusal(run: () => unknown, name: MetadataErrorName, ...named: readonly string[]): void {
  const error = caught(run);
  expect(error.name_).toBe(name);
  for (const text of named) expect(error.message).toContain(text);
}

describe('the repo pattern library (DEFAULT_PATTERN_DIR)', () => {
  it('every repo pattern validates and expands', () => {
    const loaded = loadPatterns(DEFAULT_PATTERN_DIR);
    const ids = ['pattern.low_octave_walk', 'pattern.repeated_low_notes', 'pattern.single_low_note'];
    expect(loaded.patterns.map((p) => p.id)).toEqual(ids);
    expect(loaded.sources.map((s) => s.id)).toEqual(ids);
    for (const source of loaded.sources) {
      expect(source.sha256).toMatch(/^[0-9a-f]{64}$/);
      const bytes = fs.readFileSync(path.join(DEFAULT_PATTERN_DIR, `${source.id}.json`));
      expect(source.sha256).toBe(createHash('sha256').update(bytes).digest('hex'));
    }
    for (const p of loaded.patterns) {
      const steps = p.events.map((event) => ({ kind: 'event' as const, event }));
      expect(expandMidi([{ kind: 'sequence', atMs: 0, steps }], { sampleRate: 48000 })).toHaveLength(p.events.length);
      for (const event of p.events) {
        expect(event.channel).toBe(0);
        if (event.type === 'noteOn') expect(event.velocity).toBe(100);
      }
    }
  });

  it('the three patterns hold what plan section 3.21 names', () => {
    const byId = new Map(loadPatterns(DEFAULT_PATTERN_DIR).patterns.map((p) => [p.id, p]));
    const shape = (id: string): unknown => {
      const p = byId.get(id);
      return p === undefined ? undefined : { durationMs: p.durationMs, events: p.events.map((e) => [e.type, e.timeMs, e.note]) };
    };

    expect(shape('pattern.single_low_note')).toEqual({ durationMs: 5000, events: [['noteOn', 0, 36], ['noteOff', 4000, 36]] });

    const repeated: unknown[] = [];
    for (let i = 0; i < 8; ++i) repeated.push(['noteOn', i * 500, 36], ['noteOff', i * 500 + 250, 36]);
    expect(shape('pattern.repeated_low_notes')).toEqual({ durationMs: 4000, events: repeated });

    const walk: unknown[] = [];
    [36, 48, 43, 41].forEach((note, i) => walk.push(['noteOn', i * 500, note], ['noteOff', (i + 1) * 500, note]));
    expect(shape('pattern.low_octave_walk')).toEqual({ durationMs: 2000, events: walk });
  });
});

describe('loadPatterns rules (temp directory)', () => {
  const temp = useTempDir('krate-demo-p6-patterns-');

  function write(value: unknown, fileName = `${ID}.json`): string {
    const file = path.join(temp.path, fileName);
    fs.writeFileSync(file, typeof value === 'string' ? value : JSON.stringify(value, null, 2));
    return file;
  }

  it('reads every *.json in name order and nothing else', () => {
    write(pattern([on(0), off(100)], { id: 'pattern.b' }), 'pattern.b.json');
    write(pattern([on(0), off(100)], { id: 'pattern.a' }), 'pattern.a.json');
    write('not a pattern', 'notes.txt');
    const loaded = loadPatterns(temp.path);
    expect(loaded.patterns.map((p) => p.id)).toEqual(['pattern.a', 'pattern.b']);
    expect(loaded.patterns[0]?.events).toEqual([on(0), off(100)]);
  });

  it('an unclosed noteOn → pattern_invalid naming the file, the event index and the rule', () => {
    write(pattern([on(0), on(100, 48), off(200, 48)]));
    expectRefusal(() => loadPatterns(temp.path), 'pattern_invalid', `${ID}.json`, 'event 0', 'every noteOn closed');
  });

  it('a re-started sounding note → pattern_invalid', () => {
    write(pattern([on(0), on(100), off(200), off(300)]));
    expectRefusal(() => loadPatterns(temp.path), 'pattern_invalid', `${ID}.json`, 'event 1', 'no re-start of a sounding note');
  });

  it('a noteOff with no sounding note → pattern_invalid', () => {
    write(pattern([on(0), off(100), off(200)]));
    expectRefusal(() => loadPatterns(temp.path), 'pattern_invalid', `${ID}.json`, 'event 2', 'noteOff closes a sounding note');
  });

  it('decreasing times → pattern_invalid', () => {
    write(pattern([on(500), off(400)]));
    expectRefusal(() => loadPatterns(temp.path), 'pattern_invalid', `${ID}.json`, 'event 1', 'times non-decreasing');
  });

  it('an event after durationMs → pattern_invalid', () => {
    write(pattern([on(0), off(1200)]));
    expectRefusal(() => loadPatterns(temp.path), 'pattern_invalid', `${ID}.json`, 'event 1', 'timeMs <= durationMs');
  });

  // Phase 25 gives the demo file controllers; a pattern still holds notes only.
  it.each([
    { type: 'pitchBend', value: 8192 },
    { type: 'controlChange', controller: 1, value: 64 },
    { type: 'channelPressure', value: 64 },
    { type: 'programChange', program: 1 },
  ])('a $type event → pattern_invalid (schema, DS11)', (event) => {
    write(pattern([on(0), { timeMs: 100, channel: 0, ...event }, off(200)]));
    const error = caught(() => loadPatterns(temp.path));
    expect(error.name_).toBe('pattern_invalid');
    expect(error.message).toContain(`${ID}.json`);
    expect(error.message).toContain('event 1');
    expect(error.message).toContain('oneOf');
  });

  it('a file that is not JSON → pattern_invalid naming the file', () => {
    write('{ "schemaVersion": 1,');
    expectRefusal(() => loadPatterns(temp.path), 'pattern_invalid', `${ID}.json`);
  });

  it('a file named unlike its ID → pattern_file_name', () => {
    write(pattern([on(0), off(100)]), 'other-name.json');
    expectRefusal(() => loadPatterns(temp.path), 'pattern_file_name', 'other-name.json', `${ID}.json`);
  });

  it('schemaVersion 2 → schema_version naming 2 and 1, before the schema', () => {
    // The file also breaks the schema (a pitchBend event); the version is refused first.
    write(pattern([{ timeMs: 0, type: 'pitchBend', channel: 0, value: 0 }], { schemaVersion: 2 }));
    expectRefusal(() => loadPatterns(temp.path), 'schema_version', `${ID}.json`, 'schemaVersion 2', 'reads 1');
  });
});
