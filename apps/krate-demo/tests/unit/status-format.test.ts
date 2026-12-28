// SC-021: the status text (specs/krate-demo-phase4/spec.md SC-021, SC-005 cases 7 and 11, FR-049, FR-050, FR-101;
// plan section 3.8 "Status text", section 7 row SC-021; tasks.md T017). EXPECTED-RED until T023: every case fails with
// `not implemented yet (T023 ...)` while the fixture creates the project.
// The two pinned texts are written by hand from FR-020's kind order (plugin-metadata before plugin-build), FR-046's
// input order in the rules table and FR-049's first-problem rule, never computed by the code under test.
// The lines about settings that were not checked: specs/krate-demo-phase15/spec.md FR-062 and
// specs/krate-demo-phase22/spec.md FR-048.

import { describe, expect, it } from 'vitest';

import { formatStatus } from '../../src/cli/format-status.ts';
import { runCli } from '../../src/cli/run.ts';
import { standInAssembly } from '../helpers/assembly-project.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** SC-005 case 7: segment s2 removed, its narration element untouched. */
const AFTER_CASE_7 = [
  'project <project>',
  'modified demo-file demo.json',
  'current plugin-metadata metadata/plugin-metadata.json',
  'current plugin-build metadata/plugin-build.json',
  'stale validation-report validation/validation-report.json (demo-file modified)',
  'current execution-log:s1 execution/segments/s1/execution-log.json',
  'stale execution-log:s2 execution/segments/s2/execution-log.json (part segment-replay:s2 absent)',
  'current screen-recording:s1 media/segments/s1/screen-recording.mkv',
  'stale screen-recording:s2 media/segments/s2/screen-recording.mkv (part segment-replay:s2 absent)',
  'current plugin-audio:s1 media/segments/s1/plugin-audio.wav',
  'stale plugin-audio:s2 media/segments/s2/plugin-audio.wav (part segment-replay:s2 absent)',
  'current voice-audio:n1 voice/n1.wav',
  'current voice-audio:n2 voice/n2.wav',
  'stale narration-track media/narration.wav (part timeline changed)',
  'stale subtitles media/subtitles.srt (part timeline changed)',
  'stale assembly-config render/assembly.json (part titles changed)',
  'stale final-video render/final-demo.mp4 (assembly-config stale)',
  'narration not checked: demo.json has schemaVersion missing, this build reads 1; run krate-demo validate',
  'summary: current 7, modified 1, missing 0, stale 8, not-recorded 0',
  '',
].join('\n');

/** SC-005 case 11: a third segment s3 added, nothing recorded for it; each not-recorded line where its entry would be. */
const AFTER_CASE_11 = [
  'project <project>',
  'modified demo-file demo.json',
  'current plugin-metadata metadata/plugin-metadata.json',
  'current plugin-build metadata/plugin-build.json',
  'stale validation-report validation/validation-report.json (demo-file modified)',
  'current execution-log:s1 execution/segments/s1/execution-log.json',
  'current execution-log:s2 execution/segments/s2/execution-log.json',
  'not-recorded execution-log:s3',
  'current screen-recording:s1 media/segments/s1/screen-recording.mkv',
  'current screen-recording:s2 media/segments/s2/screen-recording.mkv',
  'not-recorded screen-recording:s3',
  'current plugin-audio:s1 media/segments/s1/plugin-audio.wav',
  'current plugin-audio:s2 media/segments/s2/plugin-audio.wav',
  'not-recorded plugin-audio:s3',
  'current voice-audio:n1 voice/n1.wav',
  'current voice-audio:n2 voice/n2.wav',
  'stale narration-track media/narration.wav (part timeline changed)',
  'stale subtitles media/subtitles.srt (part timeline changed)',
  'stale assembly-config render/assembly.json (part titles changed)',
  'stale final-video render/final-demo.mp4 (assembly-config stale)',
  'narration not checked: demo.json has schemaVersion missing, this build reads 1; run krate-demo validate',
  'summary: current 10, modified 1, missing 0, stale 5, not-recorded 3',
  '',
].join('\n');

/**
 * The fixture project with a readable assembly: `status` reads it, and the fixture's own stand-in would be stale for
 * that reason alone (Phase 15 FR-071). The video is recorded again because it depends on the assembly.
 */
async function buildProject(root: string): Promise<FixtureProject> {
  const f = await buildFixtureProject(root);
  f.writeArtifact('assembly-config', undefined, standInAssembly(f.snapshot().plugin));
  await f.record('assembly-config');
  await f.record('final-video');
  return f;
}

/** `krate-demo status <dir>` in process; stdout with the project path replaced by `<project>`. */
async function statusText(f: FixtureProject): Promise<string> {
  const out: string[] = [];
  const err: string[] = [];
  const code = await runCli(['status', f.dir], {
    cwd: f.root,
    env: f.env,
    stdout: (text) => out.push(text),
    stderr: (text) => err.push(text),
  });
  expect(err.join('')).toBe('');
  expect(code).toBe(0);
  return out.join('').split(f.dir).join('<project>');
}

describe('SC-021 status text', () => {
  const tmp = useTempDir();

  it('after case 7', async () => {
    const f = await buildProject(tmp.path);
    const doc = f.demo();
    doc.segments = doc.segments.filter((s) => s.id !== 's2');
    f.writeDemo(doc);
    expect(await statusText(f)).toBe(AFTER_CASE_7);
  });

  it('after case 11', async () => {
    const f = await buildProject(tmp.path);
    const doc = f.demo();
    doc.segments.push({ id: 's3', title: 'Third', startTimeMs: 24000, actions: [{ atMs: 0, set: 'p.level', value: 0.5 }] });
    f.writeDemo(doc);
    expect(await statusText(f)).toBe(AFTER_CASE_11);
  });
});

describe('settings that were not checked', () => {
  const report = { lines: [], counts: { current: 0, modified: 0, missing: 0, stale: 0, 'not-recorded': 0 } };
  const SUMMARY = 'summary: current 0, modified 0, missing 0, stale 0, not-recorded 0';

  it('one line for each preset, after that of the assembly and before the summary', () => {
    const text = formatStatus('<project>', report, { segments: [] }, 'a reason', [
      { id: 'one', problem: 'publishing/one.json at /id: a problem\nof two lines' },
      { id: 'two', problem: 'publishing/two.json: does not exist' },
    ]);
    expect(text.split('\n')).toEqual([
      'project <project>',
      'assembly settings not checked: a reason',
      'the settings of publish/one/ were not checked: publishing/one.json at /id: a problem of two lines',
      'the settings of publish/two/ were not checked: publishing/two.json: does not exist',
      SUMMARY,
      '',
    ]);
  });

  it('none when every preset could be read', () => {
    expect(formatStatus('<project>', report, { segments: [] })).toBe(`project <project>\n${SUMMARY}\n`);
  });
});
