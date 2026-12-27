// What still stands in the way of a preview or an export (specs/krate-demo-phase14/plan.md section 3.12 "Readiness"; spec
// SC-012, DS9, FR-031 to FR-033, FR-036; tasks.md T040).

import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { Readiness } from '../../src/narration/index.ts';
import { notRecordedLine, runSegmentCommand } from '../../src/narration/readiness.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-ready-');
const importer = createNarrationImporter();

const readinessOf = async (project: NarrationTestProject): Promise<Readiness> => importer.readiness(await project.open());
const resultsOf = (r: Readiness): readonly string[] => r.segments.map((s) => s.result);

/** Exactly these lines, in this order: each names its segment and matches its reason. */
function expectRefusals(r: Readiness, expected: readonly (readonly [string, RegExp])[]): void {
  expect(r.exportRefusals).toHaveLength(expected.length);
  expected.forEach(([segment, reason], i) => {
    const line = r.exportRefusals[i] ?? '';
    expect(line.startsWith(`segment ${segment}: `), line).toBe(true);
    expect(line).toMatch(reason);
    expect(line).not.toContain('\n');
  });
}

describe('readiness', () => {
  it('exactly five refusals', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'gone', voice: { state: 'missing' } },
      { id: 'old', voice: { state: 'stale' } },
      { id: 'broken', voice: { state: 'unusable' } },
      { id: 'again', voice: { durationMs: 9700 } }, // 5000 ms at one point
      { id: 'never', voice: { durationMs: 15_700 } }, // 11000 ms at one point
      { id: 'good' },
    ]);
    const ready = await readinessOf(project);
    expectRefusals(ready, [
      ['gone', /gone_voice is missing/], ['old', /old_voice is stale/],
      ['broken', /broken_voice is unusable: the WAV was changed/],
      ['again', /recorded again.*5000 ms/], ['never', /does not fit.*11000 ms/],
    ]);
    // Each names the command that repairs it, but for the text, which only the user can shorten (Phase 16 FR-007).
    const importVoice = `krate-demo import-voice "${project.dir}" --from <dir>`;
    [importVoice, importVoice, importVoice, `krate-demo run "${project.dir}" --host <exe> --segment again`]
      .forEach((command, i) => {
        expect(ready.exportRefusals[i]).toContain(command);
      });
    expect(ready.exportRefusals[4]).not.toContain('krate-demo');
    expect(ready.previewAllowed).toBe(true);
    expect(ready.missingRecordings).toEqual([]);
    expect(ready.segments).toEqual([
      { segmentId: 'gone', narrationSegmentId: 'gone_voice', voiceState: 'missing', result: 'no_voice', missingMs: 0 },
      { segmentId: 'old', narrationSegmentId: 'old_voice', voiceState: 'stale', result: 'no_voice', missingMs: 0 },
      {
        segmentId: 'broken', narrationSegmentId: 'broken_voice', voiceState: 'unusable', result: 'no_voice', missingMs: 0,
        voiceReason: 'the WAV was changed',
      },
      { segmentId: 'again', narrationSegmentId: 'again_voice', voiceState: 'current', result: 'needs_rerecording', missingMs: 5000 },
      { segmentId: 'never', narrationSegmentId: 'never_voice', voiceState: 'current', result: 'does_not_fit', missingMs: 11_000 },
      { segmentId: 'good', narrationSegmentId: 'good_voice', voiceState: 'current', result: 'fits', missingMs: 0 },
    ]);

    // The preview's timeline is whole: the missing time shows as a freeze (FR-032).
    const { items, durationMs } = await importer.fit(await project.open());
    expect(items.map((i) => (i.kind === 'segment' ? [i.segmentId, i.startMs] : i)))
      .toEqual([['gone', 0], ['old', 5000], ['broken', 10_000], ['again', 15_000], ['never', 25_000], ['good', 41_000]]);
    expect(durationMs).toBe(46_000);
  });

  it('each reason gives exactly its line (Phase 16 plan section 3.2)', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'unrecorded', recording: false },
      { id: 'gone', voice: { state: 'missing' } },
      { id: 'old', voice: { state: 'stale' } },
      { id: 'broken', voice: { state: 'unusable' } },
      { id: 'again', voice: { durationMs: 9700 } },
      { id: 'never', voice: { durationMs: 15_700 } },
      { id: 'good' },
    ]);
    const { exportRefusals } = await readinessOf(project);
    const importVoice = `run krate-demo import-voice "${project.dir}" --from <dir>`;
    const run = (id: string): string => `run krate-demo run "${project.dir}" --host <exe> --segment ${id}`;
    expect(exportRefusals).toEqual([
      `segment unrecorded: it has no current recording; ${run('unrecorded')}`,
      `segment gone: voice file gone_voice is missing; ${importVoice}`,
      `segment old: voice file old_voice is stale: the text changed since the import; ${importVoice}, `
        + 'with --confirm-text old_voice if the old recording still fits the new text',
      `segment broken: voice file broken_voice is unusable: the WAV was changed; ${importVoice}`,
      `segment again: it has to be recorded again, its narration needs 5000 ms more; ${run('again')}`,
      'segment never: its narration does not fit, it needs 11000 ms more: shorten the text or lengthen the demonstration',
    ]);
    expect(notRecordedLine(project.dir, 'unrecorded')).toBe(exportRefusals[0]);
  });

  it('runSegmentCommand quotes the project folder', () => {
    expect(runSegmentCommand('C:\\a b', 'x')).toBe('krate-demo run "C:\\a b" --host <exe> --segment x');
  });

  it('one missing recording', async () => {
    const project = await buildNarrationProject(temp.path, [{ id: 'one' }, { id: 'two', recording: false }, { id: 'three' }]);
    const ready = await readinessOf(project);
    expectRefusals(ready, [['two', /no current recording/]]);
    expect(ready.previewAllowed).toBe(false);
    expect(ready.missingRecordings).toEqual(['two']);
    expect(resultsOf(ready)).toEqual(['fits', 'not_recorded', 'fits']);
    await expect(importer.fit(await project.open())).rejects.toMatchObject({ name_: 'not_recorded', data: ['two'] });
  });

  it('a stale log counts the same', async () => {
    const project = await buildNarrationProject(temp.path);
    await project.editDemo((demo) => ({
      ...demo,
      segments: demo.segments.map((s) => (s.id !== 'second' ? s
        : { ...s, actions: [{ type: 'wait' as const, durationMs: 2500 }, { type: 'wait' as const, durationMs: 2500 }] })),
    }));
    const { pm } = await project.open();
    expect((await pm.status()).lines.find((l) => l.kind === 'execution-log' && l.key === 'second')?.state).toBe('stale');

    const ready = await readinessOf(project);
    expectRefusals(ready, [['second', /no current recording/]]);
    expect(ready.previewAllowed).toBe(false);
    expect(ready.missingRecordings).toEqual(['second']);
    await expect(importer.fit(await project.open())).rejects.toMatchObject({ name_: 'not_recorded', data: ['second'] });
  });

  it('nothing to refuse', async () => {
    const ready = await readinessOf(await buildNarrationProject(temp.path));
    expect(ready.exportRefusals).toEqual([]);
    expect(ready.previewAllowed).toBe(true);
    expect(ready.missingRecordings).toEqual([]);
    expect(resultsOf(ready)).toEqual(['fits', 'fits', 'fits']);
  });

  it('a segment with two reasons has two lines', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'one' }, { id: 'two', voice: { state: 'missing' }, recording: false },
    ]);
    const ready = await readinessOf(project);
    expectRefusals(ready, [['two', /no current recording/], ['two', /two_voice is missing/]]);
    expect(resultsOf(ready)).toEqual(['fits', 'not_recorded']);
  });

  it('an unrecorded earlier segment still uses up the timeline', async () => {
    // The file ends at 7675000 ms, 5000 ms before the limit, and `late` needs 4000 ms.
    const results = async (folder: string, earlyVoiceMs: number): Promise<readonly string[]> => {
      const project = await buildNarrationProject(path.join(temp.path, folder), [
        { id: 'early', voice: { durationMs: earlyVoiceMs }, recording: false },
        { id: 'middle' },
        { id: 'late', startTimeMs: 7_670_000, voice: { durationMs: 9000 } },
      ]);
      return resultsOf(await readinessOf(project));
    };
    // `early` needs 4000 ms too.
    expect(await results('full', 8700)).toEqual(['not_recorded', 'fits', 'does_not_fit']);
    // It needs nothing.
    expect(await results('free', 4700)).toEqual(['not_recorded', 'fits', 'needs_rerecording']);
  });
});
