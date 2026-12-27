// The not-recorded state (specs/krate-demo-phase4/spec.md SC-029, FR-045, FR-049, FR-050, FR-052, FR-101; plan
// sections 3.5, 3.8 and section 7 row SC-029; tasks.md T016). EXPECTED-RED until T023: every case fails with
// `not implemented yet (T023 ...)` while the fixture creates the project.
// Every expected line is written by hand from FR-050's manifest order (kind in FR-020 order, then key) and plan
// section 3.8's status text, never computed by the code under test.
// Phase 22 (specs/krate-demo-phase22/spec.md FR-048 last point, DS10; tasks.md T025): a preset that was never exported
// has no line.
// Phase 23 (specs/krate-demo-phase23/plan.md 3.7, PD6; tasks.md T032): a segment without element areas has no line for them.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** The three recorded roots, in manifest order (FR-020: plugin-metadata comes before plugin-build). */
const ROOT_LINES: readonly string[] = [
  'current demo-file demo.json',
  'current plugin-metadata metadata/plugin-metadata.json',
  'current plugin-build metadata/plugin-build.json',
];

/** SC-029's eight lines, in manifest order. */
const EIGHT_NOT_RECORDED: readonly string[] = [
  'not-recorded execution-log:s1',
  'not-recorded execution-log:s2',
  'not-recorded screen-recording:s1',
  'not-recorded screen-recording:s2',
  'not-recorded plugin-audio:s1',
  'not-recorded plugin-audio:s2',
  'not-recorded voice-audio:n1',
  'not-recorded voice-audio:n2',
];

/** The unkeyed kinds a 'roots' project has no entry for: never reported (FR-101). */
const ABSENT_UNKEYED = ['validation-report', 'narration-track', 'subtitles', 'assembly-config', 'final-video'];

/** The published files of the preset `web`, in manifest order (Phase 22 plan 3.9). */
const WEB_FILES = [
  { kind: 'published-assembly', path: 'publish/web/assembly.json' },
  { kind: 'published-subtitles', path: 'publish/web/subtitles.srt' },
  { kind: 'published-thumbnail', path: 'publish/web/thumbnail.jpg' },
  { kind: 'published-video', path: 'publish/web/video.mp4' },
] as const;

interface StatusRun {
  readonly code: number;
  readonly stdout: string;
  readonly stderr: string;
  /** stdout split into lines, the trailing empty one dropped. */
  readonly lines: readonly string[];
}

/** `krate-demo status <dir>` in process; the project listing (path, size, mtime, SHA-256) equal before and after. */
async function status(f: FixtureProject): Promise<StatusRun> {
  const before = listTree(f.dir);
  const out: string[] = [];
  const err: string[] = [];
  const code = await runCli(['status', f.dir], {
    cwd: f.root,
    env: f.env,
    stdout: (text) => out.push(text),
    stderr: (text) => err.push(text),
  });
  expect(listTree(f.dir), 'status writes nothing (FR-051, SC-008)').toEqual(before);
  const stdout = out.join('');
  const lines = stdout.split('\n');
  if (lines.at(-1) === '') lines.pop();
  return { code, stdout, stderr: err.join(''), lines };
}

/** The `kind:key` of every line about a published file, whatever its state. */
function publishedIds(run: StatusRun): string[] {
  return run.lines.map((line) => line.split(' ')[1] ?? '').filter((id) => id.startsWith('published-'));
}

function notRecordedLines(run: StatusRun): string[] {
  return run.lines.filter((line) => line.startsWith('not-recorded '));
}

describe('SC-029 not-recorded', () => {
  const tmp = useTempDir();

  it('a roots-only project reports eight not-recorded lines in manifest order and exits 0', async () => {
    const f = await buildFixtureProject(tmp.path, { record: 'roots' });
    const run = await status(f);
    expect(run.stderr).toBe('');
    expect(run.code).toBe(0);
    expect(run.lines[0]).toMatch(/^project /);
    // Each not-recorded line sits where its entry would (FR-050), after the three roots.
    expect(run.lines.slice(1)).toEqual([
      ...ROOT_LINES,
      ...EIGHT_NOT_RECORDED,
      'narration not checked: demo.json has schemaVersion missing, this build reads 1; run krate-demo validate',
      'summary: current 3, modified 0, missing 0, stale 0, not-recorded 8',
    ]);
    for (const kind of ABSENT_UNKEYED) {
      expect(
        run.lines.filter((line) => line.split(' ')[1]?.split(':')[0] === kind),
        `no line for ${kind}`,
      ).toEqual([]);
    }
    expect(publishedIds(run), 'no line for a published kind').toEqual([]);
    expect(run.stdout, 'no line for element-areas').not.toContain('element-areas');
  });

  it('areas recorded for s1 only: a line for s1 after plugin-audio, none for s2, the other three still reported', async () => {
    const f = await buildFixtureProject(tmp.path, { record: 'roots' });
    await f.record('validation-report');
    f.writeArtifact('element-areas', 's1', 'areas of s1\n');
    await f.record('element-areas', 's1');
    const run = await status(f);
    expect(run.stderr).toBe('');
    expect(run.code).toBe(0);
    expect(notRecordedLines(run)).toEqual(EIGHT_NOT_RECORDED);
    const at = run.lines.indexOf('current element-areas:s1 execution/segments/s1/element-areas.json');
    expect(run.lines[at - 1]).toBe('not-recorded plugin-audio:s2');
    expect(run.lines[at + 1]).toBe('not-recorded voice-audio:n1');
    expect(run.lines.filter((line) => line.includes('element-areas'))).toHaveLength(1);
  });

  it('with the four files of web recorded, status lists exactly these and no other preset', async () => {
    const f = await buildFixtureProject(tmp.path);
    for (const { kind, path: relative } of WEB_FILES) {
      const file = path.join(f.dir, ...relative.split('/'));
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, `${kind}\n`);
      await f.pm.record({ kind, key: 'web', path: relative });
    }
    const run = await status(f);
    expect(run.stderr).toBe('');
    expect(run.code).toBe(0);
    expect(publishedIds(run)).toEqual(WEB_FILES.map(({ kind }) => `${kind}:web`));
    expect(notRecordedLines(run)).toEqual([]);
  });

  const nothingImplied: readonly (readonly [string, (f: FixtureProject) => void])[] = [
    [
      'demo.json missing',
      (f) => {
        fs.rmSync(f.absPathOf('demo-file'));
      },
    ],
    [
      'demo.json not JSON',
      (f) => {
        f.writeArtifact('demo-file', undefined, '{ "segments": [ { "id": "s1" ');
      },
    ],
    [
      'demo.json without segments and narration',
      (f) => {
        f.writeDemo({ title: 'Fixture demo' });
      },
    ],
  ];

  it.each(nothingImplied)('%s: no not-recorded line', async (_name, edit) => {
    const f = await buildFixtureProject(tmp.path, { record: 'roots' });
    edit(f);
    const run = await status(f);
    expect(run.stderr).toBe('');
    // The demo-file entry is missing or modified; the exit code is still 0 (FR-052).
    expect(run.code).toBe(0);
    expect(notRecordedLines(run)).toEqual([]);
    expect(run.lines.at(-1)).toMatch(/^summary: .*, not-recorded 0$/);
  });

  it('a segment id that fails FR-019 (con) gives no line', async () => {
    const f = await buildFixtureProject(tmp.path, { record: 'roots' });
    const doc = f.demo();
    const second = doc.segments[1];
    if (second?.id !== 's2') throw new Error('fixture: segments[1] is not s2');
    second.id = 'con';
    f.writeDemo(doc);
    const run = await status(f);
    expect(run.stderr).toBe('');
    expect(run.code).toBe(0);
    expect(notRecordedLines(run)).toEqual([
      'not-recorded execution-log:s1',
      'not-recorded screen-recording:s1',
      'not-recorded plugin-audio:s1',
      'not-recorded voice-audio:n1',
      'not-recorded voice-audio:n2',
    ]);
    expect(run.stdout).not.toMatch(/:con\b/i);
    expect(run.lines.at(-1)).toMatch(/^summary: .*, not-recorded 5$/);
  });
});
