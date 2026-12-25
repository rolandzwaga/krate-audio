// The highlight count on whole files (specs/krate-demo-phase12/spec.md SC-035, FR-068; plan section 3.8; tasks.md T050).
// The example plugin allows two highlights at once.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { LiveAction } from '../../src/engine/compile.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { liveHoldPoints } from '../../src/validator/timeline.ts';
import type { SegmentHold } from '../../src/validator/timeline.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { demoBytes, exampleSnapshot, oneSegmentFile, presentationContext, readFixtureJson } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const tmp = useTempDir('krate-demo-p12-highlights-');

type Json = Record<string, unknown>;

const A = 'page.main';
const B = 'osc.wave_popup';
const C = 'main.voice_region';
const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const act = (action: string, elementId: string): Json => ({ type: 'presentation', action, elementId });
const show = (elementId: string, durationMs?: number): Json =>
  ({ ...act('highlight', elementId), ...(durationMs === undefined ? {} : { arguments: { durationMs } }) });
const clearAll: Json = { type: 'presentation', action: 'clear_all_highlights' };
const reset: Json = { type: 'presentation', action: 'reset_presentation_state' };
const TAIL = wait(1000);

function findingsOf(actions: readonly Json[], context: ValidationContext = presentationContext(), entry?: Json): readonly Finding[] {
  const file = oneSegmentFile([...actions, TAIL], entry === undefined ? undefined : { segment: { entry } });
  return validateDemo(demoBytes(file), context).report.findings;
}

const summary = (findings: readonly Finding[]): readonly string[] => findings.map((f) => `${f.ruleId} ${f.path}`);
const tooManyAt = (i: number): readonly string[] => [`too_many_highlights /segments/0/actions/${String(i)}/elementId`];

describe('SC-035 too_many_highlights', () => {
  it('two are accepted and the third is refused, naming those that show', () => {
    expect(findingsOf([show(A), show(B)])).toEqual([]);
    const findings = findingsOf([show(A), wait(300), show(B), show(C)]);
    expect(summary(findings)).toEqual(tooManyAt(3));
    expect(findings[0]?.value).toBe(C);
    expect(findings[0]?.allowed).toEqual({ description: `at most 2 highlights at once; showing: ${A}, ${B}` });
  });

  it('it is accepted after clear_highlight, clear_all_highlights and a reset', () => {
    expect(findingsOf([show(A), show(B), act('clear_highlight', A), show(C)])).toEqual([]);
    expect(findingsOf([show(A), show(B), clearAll, show(C)])).toEqual([]);
    expect(findingsOf([show(A), show(B), reset, wait(300), show(C)])).toEqual([]);
  });

  it('it is accepted after a tab switch that hides one', () => {
    expect(findingsOf([
      show(A), show(B), { type: 'select_page', pageId: 'page.filter' }, wait(300), show('filter.cutoff_control'),
    ])).toEqual([]);
    // page.main is a tab, which still shows; only the popup on its page is hidden.
    expect(summary(findingsOf([
      show(A), show(B), act('select', 'page.filter'), wait(300), show('filter.cutoff_control'), show('main.filter_tab'),
    ]))).toEqual(tooManyAt(5));
  });

  it('a timed highlight counts until 300 ms past its end: refused at 300 ms, accepted at 301 ms', () => {
    expect(summary(findingsOf([show(A), show(B, 500), wait(800), show(C)]))).toEqual(tooManyAt(3));
    expect(findingsOf([show(A), show(B, 500), wait(801), show(C)])).toEqual([]);
  });

  it('a second highlight of the same element adds none', () => {
    expect(findingsOf([show(A), show(B), show(B), show(A)])).toEqual([]);
  });

  it('collapsing a panel frees none', () => {
    expect(summary(findingsOf([
      show('env.attack_control'), show(A), act('collapse', 'env.envelope_panel'), wait(300), show(C),
    ], presentationContext(), { panels: [{ elementId: 'env.envelope_panel', expanded: true }] }))).toEqual(tooManyAt(4));
  });

  it('the limit is the plugin\'s; without its capabilities it is not judged', () => {
    const capabilities = { ...(readFixtureJson('example/presentation/capabilities.json') as Json), maxHighlights: 1 };
    expect(summary(findingsOf([show(A), show(B)], presentationContext({ presentationCapabilities: capabilities })))).toEqual(tooManyAt(1));
    expect(findingsOf([show(A), show(B), show(C)], presentationContext({ presentationCapabilities: undefined }))).toEqual([]);
  });
});

/** The most highlights that show at one moment, counted from the compiled actions alone (none of STEPS switches a tab). */
function mostShowing(live: readonly LiveAction[]): number {
  const until = new Map<string, number>();
  let most = 0;
  for (const { atMs, presentation } of live) {
    if (presentation === undefined) continue;
    const { action, elementId = '', arguments: args } = presentation;
    if (action === 'clear_all_highlights') until.clear();
    if (action === 'clear_highlight') until.delete(elementId);
    if (action !== 'highlight') continue;
    until.set(elementId, args?.durationMs === undefined ? Infinity : atMs + args.durationMs + 300);
    most = Math.max(most, [...until.values()].filter((end) => atMs <= end).length);
  }
  return most;
}

describe('SC-035 a file accepted without holds keeps the count with holds', () => {
  const STEPS: readonly Json[] = [show(A), show(B, 400), show(C, 700), act('clear_highlight', A), clearAll];
  const GAPS = [300, 701];
  const catalog = indexCatalog(exampleSnapshot());
  const release = releaseModel(DEFAULT_RUN_CONFIGURATION, undefined);

  it('no accepted file shows more than two, whatever is held', async () => {
    const context = presentationContext();
    const counts = { accepted: 0, refused: 0, compiled: 0, atTheLimit: 0 };
    const compiles: Promise<void>[] = [];
    let n = 0;
    for (const first of STEPS) for (const second of STEPS) for (const third of STEPS) for (const gap of GAPS) {
      const doc = oneSegmentFile([first, wait(gap), second, wait(300), third, TAIL]);
      const bytes = demoBytes(doc);
      const { validated, report } = validateDemo(bytes, context);
      if (validated === undefined) {
        expect(new Set(report.findings.map((f) => f.ruleId))).toEqual(new Set(['too_many_highlights']));
        counts.refused++;
        continue;
      }
      counts.accepted++;
      const demoFilePath = path.join(tmp.path, `demo-${String(n++)}.json`);
      fs.writeFileSync(demoFilePath, bytes);
      const segment = (doc as unknown as DemoFile).segments[0];
      if (segment === undefined) throw new Error('no segment');
      const points = liveHoldPoints(resolveSegment(segment, 0, catalog, release)).map((p) => p.actionIndex);
      expect(points.length).toBeGreaterThanOrEqual(3);
      const hold = (actionIndex: number | null, holdMs: number): SegmentHold => ({ actionIndex, holdMs });
      const lists: readonly (readonly SegmentHold[])[] = [
        [], ...points.map((p) => [hold(p, 250)]), points.map((p) => hold(p, 250)), points.map((p, i) => hold(p, 1000 * (i + 1))),
      ];
      for (const holds of lists) {
        compiles.push(compile(validated, {
          demoFilePath, ...DEFAULT_RUN_CONFIGURATION, ...(holds.length === 0 ? {} : { holds: new Map([['intro', holds]]) }),
        }).then((compiled) => {
          const live = compiled.segments[0]?.liveActions ?? [];
          expect(live).toHaveLength(3);
          const most = mostShowing(live);
          expect(most, `${JSON.stringify(doc.segments)} held ${JSON.stringify(holds)}`).toBeLessThanOrEqual(2);
          counts.compiled++;
          if (most === 2) counts.atTheLimit++;
        }));
      }
    }
    await Promise.all(compiles);
    expect(counts.accepted + counts.refused).toBe(250);
    for (const [name, count] of Object.entries(counts)) expect(count, name).toBeGreaterThan(0);
  });
});
