// The engine's schedule pieces (specs/krate-demo-phase10/plan.md section 3.7, PD1, PD2; tasks.md T013 and correction
// 14; spec DS4 step 5, DS9, FR-024, FR-074, the pure half of SC-009, SC-025 and SC-026). The Profundum fixture
// (tests/fixtures/demo-files/profundum/) is compiled as tests/unit/compile.test.ts:295-310 does. Samples are recomputed
// through the adapter's own expanders, expandTransitions (src/host/transitions.ts:106) and expandMidi
// (src/host/midi.ts:138), so a piece is checked against exactly what one whole upload would place.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { beforeAll, describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo, CompiledMidi, CompiledSegment, CompiledTransition } from '../../src/engine/compile.ts';
import { audibleIntervals, blockingActions, cutPieces, gridMs } from '../../src/engine/pieces.ts';
import type { Piece } from '../../src/engine/pieces.ts';
import type { StartValue } from '../../src/engine/start-values.ts';
import { expandMidi, isNoteEntry } from '../../src/host/midi.ts';
import type { MidiForm } from '../../src/host/midi.ts';
import type { WireNoteEntry, WireParamEntry } from '../../src/host/protocol.ts';
import { expandTransitions } from '../../src/host/transitions.ts';
import type { ExpandContext, TransitionForm } from '../../src/host/transitions.ts';
import type { ScheduleItem, VstParamId } from '../../src/host/types.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { DEMO_FILES_DIR, demoBytes, oneSegmentFile, presentationContext, readFixtureJson } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const RATES = [44100, 48000, 96000] as const;
const BLOCK = 256;
const CONTENT_START = 123457; // any content start sample: every bar is relative to it

const tmp = useTempDir('krate-demo-p12-pieces-');

let compiled: CompiledDemo;

beforeAll(async () => {
  const dir = path.join(DEMO_FILES_DIR, 'profundum');
  const snapshotFile = path.join(dir, 'plugin-metadata.json');
  const demoFilePath = path.join(dir, 'demo.json');
  const snapshot = readSnapshot(snapshotFile);
  const result = validateDemo(new Uint8Array(fs.readFileSync(demoFilePath)), {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(snapshotFile)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    runConfiguration: { sampleRate: 48000, blockSize: BLOCK, channels: 'stereo' },
  });
  expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (result.validated === undefined) throw new Error('not issued');
  compiled = await compile(result.validated, { demoFilePath, sampleRate: 48000, blockSize: BLOCK });
});

function segmentNamed(id: string): CompiledSegment {
  const s = compiled.segments.find((x) => x.id === id);
  if (s === undefined) throw new Error(`no segment ${id}`);
  return s;
}

/** A run-time start for every `fromAtRunTime` transition, each a distinct value (what start-values.ts reads). */
function startsOf(seg: CompiledSegment): StartValue[] {
  const out: StartValue[] = [];
  seg.transitions.forEach((t, transitionIndex) => {
    if (t.fromAtRunTime !== true || t.kind !== 'ramp') return;
    out.push({ transitionIndex, parameter: t.parameter, clearedBy: 'entry', value: 0.125 + 0.0625 * transitionIndex, valueString: 'x' });
  });
  return out;
}

const actionIndex = (p: string): number => Number(/\/actions\/(\d+)$/.exec(p)?.[1]);

const isMidi = (item: ScheduleItem): item is MidiForm =>
  item.kind === 'note' || item.kind === 'chord' || item.kind === 'sequence' || item.kind === 'wait' ||
  item.kind === 'control' || item.kind === 'program';
const isTransition = (item: ScheduleItem): item is TransitionForm => !isMidi(item) && item.kind !== 'slate';

/** The adapter's expansion context with every parameter automatable; `current()` must never be needed. */
function expandContext(sampleRate: number, firstTransition: number): ExpandContext {
  const ids = new Map<string, number>();
  return {
    sampleRate, blockSize: BLOCK, firstTransition,
    resolve: (id) => {
      const n = ids.get(id) ?? ids.size + 1;
      ids.set(id, n);
      return { vstId: n as VstParamId, canAutomate: true }; // the brand, as src/engine/compile.ts:153
    },
    current: (id) => Promise.reject(new Error(`current(${id}) was needed: a ramp reached the adapter without from`)),
  };
}

/** The whole-upload form of a compiled transition: its run-time start filled in (the expanders ignore `path`). */
function wholeTransition(t: CompiledTransition, starts: readonly StartValue[], k: number): TransitionForm {
  if (t.fromAtRunTime !== true || t.kind !== 'ramp') return t;
  const start = starts.find((s) => s.transitionIndex === k);
  if (start === undefined) throw new Error(`no start for transition ${String(k)}`);
  return { ...t, from: start.value };
}

const absParams = (entries: readonly WireParamEntry[], base: number): unknown[] =>
  entries.map((e) => ({ sample: base + Number(e.sample), id: e.id, value: e.value, transition: e.transition }));
const absNotes = (entries: readonly WireNoteEntry[], base: number): unknown[] =>
  entries.map((e) => ({ ...e, sample: base + Number(e.sample) }));

describe('T013 gridMs (PD1)', () => {
  it('gridMs is 1000 / gcd(sampleRate, 1000)', () => {
    expect(gridMs(48000)).toBe(1);
    expect(gridMs(44100)).toBe(10);
    expect(gridMs(96000)).toBe(1);
  });
});

describe('T013 cutPieces on the Profundum fixture (FR-024, DS4 step 5)', () => {
  it('piece counts and membership by action index', () => {
    expect(cutPieces(segmentNamed('the_mass'), startsOf(segmentNamed('the_mass')), 48000)).toHaveLength(1);
    expect(cutPieces(segmentNamed('bass_morph'), startsOf(segmentNamed('bass_morph')), 48000)).toHaveLength(1);

    for (const seg of compiled.segments) {
      const pieces = cutPieces(seg, startsOf(seg), 48000);
      expect(pieces).toHaveLength(1 + seg.liveActions.length);
      const live = seg.liveActions.map((a) => actionIndex(a.path));
      pieces.forEach((p, k) => {
        expect(p.index).toBe(k);
        expect(p.afterLiveAction).toBe(k === 0 ? null : seg.liveActions[k - 1]?.path);
        const lo = k === 0 ? -1 : (live[k - 1] ?? Infinity);
        const hi = live[k] ?? Infinity;
        for (const ap of p.actionPaths) {
          const j = actionIndex(ap);
          expect(j > lo && j < hi, `${seg.id} piece ${String(k)} holds ${ap}`).toBe(true);
        }
      });
      // Every action with items is in exactly one piece; an action's items stay in its piece.
      const withItems = [...new Set([...seg.transitions, ...seg.midi].map((f) => f.path))].sort((a, b) => actionIndex(a) - actionIndex(b));
      expect(pieces.flatMap((p) => p.actionPaths)).toEqual(withItems);
      expect(pieces.reduce((n, p: Piece) => n + p.items.length, 0)).toBe(seg.transitions.length + seg.midi.length);
    }

    const glide = segmentNamed('glide_line');
    const pieces = cutPieces(glide, startsOf(glide), 48000);
    expect(pieces).toHaveLength(2);
    // The load_preset is action 0: piece 0 holds j < 0 (nothing, still uploaded), piece 1 the rest.
    expect(pieces[0]?.items).toEqual([]);
    expect(pieces[0]?.actionPaths).toEqual([]);
    expect(pieces[1]?.afterLiveAction).toBe('/segments/2/actions/0');
    expect(pieces[1]?.actionPaths).toEqual(['/segments/2/actions/2', '/segments/2/actions/3', '/segments/2/actions/5']);
  });

  it('SC-009 and SC-025: every absolute sample equals the single-upload expansion, item by item', async () => {
    for (const sr of RATES) {
      for (const seg of compiled.segments) {
        const starts = startsOf(seg);
        const pieces = cutPieces(seg, starts, sr);
        const g = gridMs(sr);

        // Rebasing (PD1): B on the grid, at or below the piece's earliest item; B * sr / 1000 an exact integer.
        for (const p of pieces) {
          if (p.index === 0) expect(p.baseMs).toBe(0);
          expect(p.baseMs % g).toBe(0);
          expect(p.baseSamples).toBe((p.baseMs * sr) / 1000);
          expect(Number.isInteger(p.baseSamples)).toBe(true);
          for (const item of p.items) {
            if ('atMs' in item) expect(item.atMs).toBeGreaterThanOrEqual(0);
          }
        }

        // Transitions: piece k's items in upload order, numbered on from the earlier pieces (as the adapter does),
        // against the whole segment expanded in one call.
        const whole = await expandTransitions(seg.transitions.map((t, k) => wholeTransition(t, starts, k)), expandContext(sr, 0));
        const pieced: unknown[] = [];
        let first = 0;
        for (const p of pieces) {
          const forms = p.items.filter(isTransition);
          pieced.push(...absParams(await expandTransitions(forms, expandContext(sr, first)), CONTENT_START + p.baseSamples));
          first += p.transitionPaths.length;
        }
        expect(pieced, `${seg.id} at ${String(sr)} Hz`).toEqual(absParams(whole, CONTENT_START));

        // MIDI, item by item: each rebased form against its compiled form.
        const midi = pieces.flatMap((p) => p.items.filter(isMidi).map((item) => ({ item, base: CONTENT_START + p.baseSamples })));
        expect(midi).toHaveLength(seg.midi.length);
        seg.midi.forEach((m, k) => {
          const got = midi[k];
          if (got === undefined) throw new Error('missing MIDI item');
          expect(absNotes(expandMidi([got.item], { sampleRate: sr }).filter(isNoteEntry), got.base), `${m.path} at ${String(sr)} Hz`)
            .toEqual(absNotes(expandMidi([m], { sampleRate: sr }).filter(isNoteEntry), CONTENT_START));
        });
      }
    }
  });

  it('cutPieces never writes into the compiled forms', () => {
    const seg = segmentNamed('glide_line');
    const before = JSON.stringify(seg);
    const pieces = cutPieces(seg, startsOf(seg), 44100);
    expect(JSON.stringify(seg)).toBe(before);
    expect(pieces[1]?.baseMs).toBeGreaterThan(0); // a rebased piece: its items are new objects
  });
});

/** The one segment of `doc`, validated with `presentationContext()` without a finding, and compiled. */
async function presentedSegment(doc: unknown): Promise<CompiledSegment> {
  const bytes = demoBytes(doc);
  const { report, validated } = validateDemo(bytes, presentationContext());
  expect(report.findings).toEqual([]);
  if (validated === undefined) throw new Error('not issued');
  const demoFilePath = path.join(tmp.path, 'demo.json');
  fs.writeFileSync(demoFilePath, bytes);
  const { sampleRate, blockSize } = validated.runConfiguration;
  const [seg] = (await compile(validated, { demoFilePath, sampleRate, blockSize })).segments;
  if (seg === undefined) throw new Error('no segment');
  return seg;
}

describe('krate-demo-phase12 T062: only a must-complete live action cuts (FR-044, PD10)', () => {
  const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
  const note = (n: number): unknown => ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs: 200 });
  const act = (action: string, elementId?: string): unknown =>
    ({ type: 'presentation', action, ...(elementId === undefined ? {} : { elementId }) });
  const highlight = act('highlight', 'osc.wave_popup');
  const clear = act('clear_highlight', 'osc.wave_popup');

  it('blockingActions: load_preset, select_page, the eight must-complete element actions and the reset', async () => {
    const live = [
      { type: 'load_preset', presetId: 'preset.bass.round' }, highlight, clear, act('clear_all_highlights'),
      act('open', 'osc.wave_popup'), act('close', 'osc.wave_popup'),
      act('expand', 'env.envelope_panel'), act('collapse', 'env.envelope_panel'), act('scroll_to', 'main.voice_region'),
      { type: 'select_page', pageId: 'page.filter' }, act('select', 'main.filter_tab'),
      act('show_tooltip', 'filter.cutoff_control.tooltip'), act('hide_tooltip', 'filter.cutoff_control.tooltip'),
      act('reset_presentation_state'),
    ];
    const seg = await presentedSegment(oneSegmentFile([...live.flatMap((a) => [a, wait(300)]), note(60), wait(3000)]));
    expect(seg.liveActions).toHaveLength(live.length);
    expect(blockingActions(seg).map((a) => a.presentation?.action ?? a.type)).toEqual([
      'load_preset', 'open', 'close', 'expand', 'collapse', 'scroll_to', 'select_page', 'select', 'show_tooltip',
      'hide_tooltip', 'reset_presentation_state',
    ]);
  });

  it('a file with only concurrent actions is 1 piece, with every item at its own time', async () => {
    const seg = await presentedSegment(oneSegmentFile([
      note(60), highlight, wait(500), note(62), clear, wait(500), act('clear_all_highlights'), note(64), wait(3000),
    ]));
    expect(seg.liveActions).toHaveLength(3);
    expect(blockingActions(seg)).toEqual([]);
    const pieces = cutPieces(seg, [], 48000);
    expect(pieces).toHaveLength(1);
    expect(pieces[0]).toMatchObject({ index: 0, afterLiveAction: null, baseMs: 0,
      actionPaths: ['/segments/0/actions/0', '/segments/0/actions/3', '/segments/0/actions/7'] });
    expect(pieces[0]?.items).toMatchObject([{ note: 60, atMs: 0 }, { note: 62, atMs: 500 }, { note: 64, atMs: 1000 }]);
  });

  it('a must-complete action cuts where it stands, with concurrent actions on both sides', async () => {
    const seg = await presentedSegment(oneSegmentFile([
      note(60), highlight, wait(500), note(62), act('open', 'osc.wave_popup'), wait(300), clear, note(64), wait(3000),
    ]));
    const pieces = cutPieces(seg, [], 48000);
    expect(pieces.map((p) => [p.afterLiveAction, p.actionPaths, p.baseMs])).toEqual([
      [null, ['/segments/0/actions/0', '/segments/0/actions/3'], 0],
      ['/segments/0/actions/4', ['/segments/0/actions/7'], 800],
    ]);
  });
});

describe('krate-demo-phase12 T062: spanning-actions.json, the engine fixture for SC-017', () => {
  it('a ramp, a sweep and a chord run from 0 to 4000 ms across every presentation action; every piece has an item', async () => {
    const seg = await presentedSegment(readFixtureJson('example/spanning-actions.json'));
    expect(seg.transitions.slice(0, 2)).toMatchObject([
      { kind: 'ramp', atMs: 0, durationMs: 4000 }, { kind: 'sweep', atMs: 0, durationMs: 4000 },
    ]);
    expect(seg.midi[0]).toMatchObject({ kind: 'chord', atMs: 0, durationMs: 4000 });
    expect(seg.liveActions.map((a) => a.presentation)).toEqual([
      { action: 'select', elementId: 'page.filter' },
      { action: 'select', elementId: 'main.filter_tab' },
      { action: 'highlight', elementId: 'filter.cutoff_control', arguments: { style: 'demo_focus' } },
      { action: 'reset_presentation_state' },
    ]);
    for (const a of seg.liveActions) expect(a.atMs > 0 && a.atMs < 4000, a.path).toBe(true);

    const pieces = cutPieces(seg, startsOf(seg), 48000);
    expect(pieces.map((p) => p.afterLiveAction)).toEqual(
      [null, '/segments/0/actions/4', '/segments/0/actions/8', '/segments/0/actions/13']);
    for (const p of pieces) expect(p.items.length, `piece ${String(p.index)}`).toBeGreaterThan(0);
  });
});

/** A hand-built segment (compile never emits a `together`), every member at 48 kHz. */
function handSegment(over: { transitions?: CompiledTransition[]; midi?: CompiledMidi[]; durationMs?: number }): CompiledSegment {
  const durationMs = over.durationMs ?? 3000;
  return {
    id: 'hand', index: 0, startTimeMs: 0, actionCount: 10, durationMs, durationSamples: Math.round(durationMs * 48),
    entry: { parameters: [] }, transitions: over.transitions ?? [], spans: (over.transitions ?? []).length > 0 ? [0] : [],
    clears: [], midi: over.midi ?? [], liveActions: [], markers: [], dry: { params: [], notes: [], controllers: [] },
  };
}

describe('krate-demo-phase25: controller and program forms (T005)', () => {
  it('a control and a program form move by the base of their piece and keep every other member', () => {
    const seg: CompiledSegment = {
      ...handSegment({ midi: [
        { kind: 'control', atMs: 200, type: 'pitchBend', value: 16383, path: '/segments/0/actions/0' },
        { kind: 'control', atMs: 1500, type: 'controlChange', controller: 1, value: 127, channel: 2,
          ramp: { from: 0, durationMs: 400 }, path: '/segments/0/actions/2' },
        { kind: 'program', atMs: 1600, program: 3, channel: 2, path: '/segments/0/actions/3' },
        { kind: 'program', atMs: 1700, program: 0, path: '/segments/0/actions/4' },
      ] }),
      liveActions: [{ path: '/segments/0/actions/1', type: 'load_preset', atMs: 1000, sample: 48000,
        timingClass: 'must_complete', presetId: 'p' }],
    };
    const [before, after] = cutPieces(seg, [], 48000);
    expect(before?.items).toEqual([{ kind: 'control', atMs: 200, type: 'pitchBend', value: 16383 }]);
    expect(after?.baseMs).toBe(1500);
    expect(after?.items).toEqual([
      { kind: 'control', atMs: 0, type: 'controlChange', controller: 1, value: 127, channel: 2, ramp: { from: 0, durationMs: 400 } },
      { kind: 'program', atMs: 100, program: 3, channel: 2 },
      { kind: 'program', atMs: 200, program: 0 },
    ]);
  });
});

describe('krate-demo-phase25 SC-014: controllers in the pieces and the audible intervals (T070)', () => {
  const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
  const midi = (action: string, members: Record<string, unknown>): unknown => ({ type: 'midi', action, ...members });
  const note = midi('play_note', { note: 60, velocity: 100, durationMs: 500 });
  const ACTIONS = [
    midi('mod_wheel', { value: 100, rampDurationMs: 300 }), wait(407), midi('mod_wheel', { value: 0 }), wait(300),
    { type: 'load_preset', presetId: 'preset.bass.round' }, wait(301),
    midi('pitch_bend', { value: 16383, rampDurationMs: 203 }), note, wait(500), midi('pitch_bend', { value: 8192 }), wait(3000),
  ];

  it('a controller before and one after a live action lie in two pieces, each entry at its sample of one whole upload', async () => {
    const seg = await presentedSegment(oneSegmentFile(ACTIONS));
    const at = (j: number): string => `/segments/0/actions/${String(j)}`;
    for (const sampleRate of RATES) {
      const pieces = cutPieces(seg, [], sampleRate);
      expect(pieces.map((p) => [p.afterLiveAction, p.actionPaths])).toEqual([
        [null, [at(0), at(2)]], [at(4), [at(6), at(7), at(9)]],
      ]);
      const options = { sampleRate, blockSize: BLOCK };
      const pieced = pieces.flatMap((p) => expandMidi(p.items.filter(isMidi), options)
        .map((e) => ({ ...e, sample: Number(e.sample) + p.baseSamples })));
      expect(pieced, `${String(sampleRate)} Hz`).toEqual(expandMidi(seg.midi, options));
      expect(pieced.filter((e) => e.kind === 'pitchBend').length).toBeGreaterThan(100);
    }
  });

  it('a segment with controllers only has no audible interval; with a note it has the one of the note', async () => {
    const controllersOnly = await presentedSegment(oneSegmentFile(ACTIONS.filter((a) => a !== note)));
    expect(controllersOnly.midi).toHaveLength(4);
    const withNote = await presentedSegment(oneSegmentFile(ACTIONS));
    const start = CONTENT_START + 1008 * 48; // the note's own time
    for (const windowMs of [1, 250]) {
      expect(audibleIntervals(controllersOnly, CONTENT_START, 48000, windowMs)).toEqual([]);
      expect(audibleIntervals(withNote, CONTENT_START, 48000, windowMs))
        .toEqual([{ startSample: start, endSample: start + windowMs * 48 }]);
    }
    // The controller events of a play_events give none either.
    const mixed = handSegment({ midi: [{ kind: 'sequence', atMs: 0, path: '/segments/0/actions/0', steps: [
      { kind: 'event', event: { timeMs: 0, type: 'pitchBend', value: 9000 } },
      { kind: 'event', event: { timeMs: 100, type: 'noteOn', note: 40, velocity: 100 } },
      { kind: 'event', event: { timeMs: 200, type: 'noteOff', note: 40 } },
    ] }] });
    expect(audibleIntervals(mixed, 0, 48000, 250)).toEqual([{ startSample: 4800, endSample: 9600 }]);
  });
});

describe('T013 transition mapping (PD2)', () => {
  it('transitionPaths counts one per immediate, ramp, sweep and together member', async () => {
    const seg = handSegment({
      transitions: [
        { kind: 'immediate', parameter: 'a', value: 0.5, atMs: 0, path: '/segments/0/actions/0' },
        { kind: 'ramp', parameter: 'b', from: 0, to: 1, durationMs: 100, atMs: 0, path: '/segments/0/actions/1' },
        { kind: 'sweep', parameter: 'c', from: 0, to: 1, durationMs: 100, halfCycles: 2, atMs: 10, path: '/segments/0/actions/2' },
        { kind: 'together', path: '/segments/0/actions/3', items: [
          { kind: 'immediate', parameter: 'd', value: 1, atMs: 20 },
          { kind: 'ramp', parameter: 'e', from: 1, to: 0, durationMs: 50, atMs: 20 },
        ] },
      ],
    });
    const [piece] = cutPieces(seg, [], 48000);
    expect(piece?.transitionPaths).toEqual([
      '/segments/0/actions/0', '/segments/0/actions/1', '/segments/0/actions/2', '/segments/0/actions/3', '/segments/0/actions/3',
    ]);
    // The adapter numbers exactly that many transitions for the piece (src/host/transitions.ts:100-103).
    const entries = await expandTransitions((piece?.items ?? []).filter(isTransition), expandContext(48000, 7));
    expect(new Set(entries.map((e) => e.transition))).toEqual(new Set([7, 8, 9, 10, 11]));
  });

  it('a ramp still lacking from throws RangeError', () => {
    const mass = segmentNamed('the_mass');
    expect(startsOf(mass).length).toBeGreaterThan(0);
    expect(() => cutPieces(mass, [], 48000)).toThrow(RangeError);
    // A start naming a transition that is not a run-time ramp is an engine defect too.
    const sweepIndex = mass.transitions.findIndex((t) => t.kind === 'sweep');
    expect(sweepIndex).toBeGreaterThanOrEqual(0);
    const wrong: StartValue = { transitionIndex: sweepIndex, parameter: 'core.edge', clearedBy: 'entry', value: 0.5, valueString: '0.5' };
    expect(() => cutPieces(mass, [...startsOf(mass), wrong], 48000)).toThrow(RangeError);
    const together = handSegment({ transitions: [{ kind: 'together', path: '/segments/0/actions/0', items: [
      { kind: 'ramp', parameter: 'e', to: 0, durationMs: 50, atMs: 0 },
    ] }] });
    expect(() => cutPieces(together, [], 48000)).toThrow(RangeError);
  });
});

describe('T013 audible intervals (DS9, FR-074, SC-026 pure half)', () => {
  // Three notes in a 3000 ms content at 48 kHz: 100 ms at 0, 1000 ms at 500, and one ending at the content's end.
  const notes: CompiledMidi[] = [
    { kind: 'note', atMs: 0, note: 40, velocity: 100, durationMs: 100, path: '/segments/0/actions/0' },
    { kind: 'note', atMs: 500, note: 41, velocity: 100, durationMs: 1000, path: '/segments/0/actions/1' },
    { kind: 'note', atMs: 2800, note: 42, velocity: 100, durationMs: 200, path: '/segments/0/actions/2' },
  ];
  const seg = handSegment({ midi: notes, durationMs: 3000 });
  const s = CONTENT_START;

  it('audible intervals default: [on, min(off, on + 250 ms)) clipped to the content, shifted', () => {
    expect(audibleIntervals(seg, s, 48000, 250)).toEqual([
      { startSample: s + 0, endSample: s + 4800 },              // 100 ms: its own length
      { startSample: s + 24000, endSample: s + 24000 + 12000 }, // 1000 ms: the 250 ms window
      { startSample: s + 134400, endSample: s + 144000 },       // ends at the content's end
    ]);
  });

  it('audible intervals 600: the 1000 ms note gives 600 ms, the 100 ms note its own length', () => {
    expect(audibleIntervals(seg, s, 48000, 600)).toEqual([
      { startSample: s + 0, endSample: s + 4800 },
      { startSample: s + 24000, endSample: s + 24000 + 28800 },
      { startSample: s + 134400, endSample: s + 144000 },
    ]);
  });

  it('audible intervals 0: none', () => {
    expect(audibleIntervals(seg, s, 48000, 0)).toEqual([]);
  });

  it('audible intervals 1: a segment has one exactly when it has one under 250 (Phase 18 FR-024)', () => {
    const note = (atMs: number, durationMs: number): CompiledMidi =>
      ({ kind: 'note', atMs, note: 40, velocity: 100, durationMs, path: '/segments/0/actions/0' });
    const cases: [CompiledMidi[], boolean][] = [
      [notes, true], [[note(900, 500)], true], [[], false], [[note(100, 0)], false], [[note(1000, 100)], false],
    ];
    for (const [midi, some] of cases) {
      const one = handSegment({ midi, durationMs: midi === notes ? 3000 : 1000 });
      expect(audibleIntervals(one, s, 48000, 1).length > 0).toBe(some);
      expect(audibleIntervals(one, s, 48000, 250).length > 0).toBe(some);
    }
  });

  it('audible intervals clipped to the content; zero-length intervals dropped', () => {
    const edge = handSegment({ durationMs: 1000, midi: [
      { kind: 'note', atMs: 100, note: 40, velocity: 100, durationMs: 0, path: '/segments/0/actions/0' },    // on == off
      { kind: 'note', atMs: 900, note: 41, velocity: 100, durationMs: 500, path: '/segments/0/actions/1' },  // past the end
      { kind: 'note', atMs: 1000, note: 42, velocity: 100, durationMs: 100, path: '/segments/0/actions/2' }, // at the end
    ] });
    expect(audibleIntervals(edge, s, 48000, 250)).toEqual([{ startSample: s + 43200, endSample: s + 48000 }]);
  });

  it('audible intervals of a sequence pair each noteOn with its noteOff', () => {
    const bass = segmentNamed('bass_morph');
    const intervals = audibleIntervals(bass, 0, 48000, 250);
    const ons = expandMidi(bass.midi, { sampleRate: 48000 }).filter((e) => e.kind === 'noteOn').length;
    expect(intervals).toHaveLength(ons);
    for (const i of intervals) {
      expect(i.endSample).toBeGreaterThan(i.startSample);
      expect(i.endSample - i.startSample).toBeLessThanOrEqual(12000);
      expect(i.endSample).toBeLessThanOrEqual(bass.durationSamples);
    }
  });
});
