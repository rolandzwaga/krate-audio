// The addendum's show_filter_cutoff as a demo file (specs/krate-demo-phase12/spec.md FR-028, SC-011; tasks.md T050): the
// five actions in their order with their values. It is written for the schema of example/presentation-schema.json, whose
// filter tab is a top-level tab that is selected by default. SC-016 runs it.

import * as path from 'node:path';
import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { EXAMPLE_DIR, exampleContext, readFixtureJson } from '../helpers/demo-files.ts';

const FILE = path.join(EXAMPLE_DIR, 'show-filter-cutoff.json');

const FIVE = [
  { type: 'presentation', action: 'select', elementId: 'main.filter_tab' },
  { type: 'presentation', action: 'highlight', elementId: 'filter.cutoff_control', arguments: { style: 'demo_focus' } },
  { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.75 },
  { type: 'midi', action: 'play_note', note: 36, velocity: 100, durationMs: 3000 },
  { type: 'presentation', action: 'clear_highlight', elementId: 'filter.cutoff_control' },
];

const validate = (): ReturnType<typeof validateDemo> =>
  validateDemo(new Uint8Array(fs.readFileSync(FILE)), exampleContext({ presentationSchema: readFixtureJson('example/presentation-schema.json') }));

describe('FR-028 show_filter_cutoff', () => {
  it('SC-011 its five actions have the types, order and values of FR-028, with only waits between them', () => {
    const doc = readFixtureJson('example/show-filter-cutoff.json') as DemoFile;
    expect(doc.segments).toHaveLength(1);
    expect(doc.segments[0]?.actions.filter((a) => a.type !== 'wait')).toEqual(FIVE);
  });

  it('SC-011 it validates with 0 findings', () => {
    const { report, validated } = validate();
    expect(report.findings).toEqual([]);
    expect(report.reviewItems).toEqual([]);
    expect(validated).toBeDefined();
  });

  it('SC-011 it compiles: the presentation actions at their cursor times, the set and the note with the highlight', async () => {
    const { validated } = validate();
    if (validated === undefined) throw new Error('not issued');
    const compiled = await compile(validated, { demoFilePath: FILE, sampleRate: 48000, blockSize: 256 });
    const [segment] = compiled.segments;
    if (segment === undefined) throw new Error('no segment');
    expect(segment.liveActions.map(({ atMs, timingClass, presentation }) => ({ atMs, timingClass, presentation }))).toEqual([
      { atMs: 0, timingClass: 'must_complete', presentation: { action: 'select', elementId: 'main.filter_tab' } },
      {
        atMs: 300, timingClass: 'concurrent',
        presentation: { action: 'highlight', elementId: 'filter.cutoff_control', arguments: { style: 'demo_focus' } },
      },
      { atMs: 5300, timingClass: 'concurrent', presentation: { action: 'clear_highlight', elementId: 'filter.cutoff_control' } },
    ]);
    expect(segment.transitions).toMatchObject([{ kind: 'immediate', parameter: 'filter.cutoff', value: 0.75, atMs: 300 }]);
    expect(segment.midi).toMatchObject([{ kind: 'note', note: 36, velocity: 100, atMs: 300, durationMs: 3000 }]);
    expect(segment.durationMs).toBe(5300);
  });
});
