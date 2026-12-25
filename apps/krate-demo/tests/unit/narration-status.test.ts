// The narration lines of `krate-demo status` (specs/krate-demo-phase14/plan.md section 3.13, PD9; spec FR-037, SC-011;
// tasks.md T052): after the artifact lines and before the summary. `status` runs in process and writes nothing.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { runCli } from '../../src/cli/run.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import { openProject } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { standInAssembly } from '../helpers/assembly-project.ts';
import { listTree } from '../helpers/listing.ts';
import { buildNarrationProject } from '../helpers/narration-project.ts';
import type { NarrationTestProject } from '../helpers/narration-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p14-status-');

/** The lines of `krate-demo status`, which exits 0, prints no error and leaves the project as it was. */
async function statusLines(project: NarrationTestProject): Promise<readonly string[]> {
  const before = listTree(project.dir);
  let out = '';
  let err = '';
  const code = await runCli(['status', project.dir], {
    cwd: project.root,
    env: project.env,
    stdout: (text) => {
      out += text;
    },
    stderr: (text) => {
      err += text;
    },
  });
  expect(err).toBe('');
  expect(code).toBe(0);
  expect(listTree(project.dir), 'status writes nothing').toEqual(before);
  expect(out.endsWith('\n')).toBe(true);
  return out.slice(0, -1).split('\n');
}

/** What `status` printed before Phase 14: the project, one line per artifact and the summary. */
async function artifactText(
  project: NarrationTestProject,
): Promise<{ readonly head: readonly string[]; readonly summary: string }> {
  const { lines, counts: c } = await (await openProject(project.dir, { env: project.env })).status();
  const artifacts = lines.map((l) => {
    const id = l.key === undefined ? l.kind : `${l.kind}:${l.key}`;
    if (l.state === 'not-recorded') return `not-recorded ${id}`;
    return `${l.state} ${id} ${l.path ?? ''}${l.reason === undefined ? '' : ` (${l.reason})`}`;
  });
  return {
    head: [`project ${project.dir}`, ...artifacts],
    summary: `summary: current ${String(c.current)}, modified ${String(c.modified)}, missing ${String(c.missing)}, ` +
      `stale ${String(c.stale)}, not-recorded ${String(c['not-recorded'])}`,
  };
}

/** The whole text: that of before Phase 14, with exactly `added` before the summary. */
async function expectAdded(project: NarrationTestProject, added: readonly string[]): Promise<void> {
  const { head, summary } = await artifactText(project);
  expect(await statusLines(project)).toEqual([...head, ...added, summary]);
}

describe('narration lines of status', () => {
  it('needs_rerecording: the missing time and the run command', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'first' }, { id: 'again', voice: { durationMs: 9700 } }, { id: 'third' }, // 5000 ms at one point
    ]);
    await expectAdded(project, [
      `needs_rerecording segment again: 5000 ms missing; krate-demo run "${project.dir}" --host <exe> --segment again`,
    ]);
  });

  it('does_not_fit: the missing time and what to change, no run command', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'first' }, { id: 'never', voice: { durationMs: 15_700 } }, { id: 'third' }, // 11000 ms at one point
    ]);
    await expectAdded(project, [
      'does_not_fit segment never: 11000 ms missing; shorten the text or lengthen the demonstration',
    ]);
  });

  it('unusable: its reason, also for a segment without a recording', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'changed', voice: { state: 'unusable' } }, { id: 'bare', recording: false }, { id: 'third' },
    ]);
    fs.rmSync(path.join(project.dir, 'voice', 'bare_voice.json'));
    await expectAdded(project, [
      'unusable voice-audio:changed_voice voice/changed_voice.wav (the WAV was changed)',
      'unusable voice-audio:bare_voice voice/bare_voice.wav (voice/bare_voice.json is missing)',
    ]);
  });

  it('several problems: one line each, in the order of the demo file', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'never', voice: { durationMs: 15_700 } }, { id: 'broken', voice: { state: 'unusable' } },
      { id: 'again', voice: { durationMs: 9700 } }, { id: 'last' },
    ]);
    await expectAdded(project, [
      'does_not_fit segment never: 11000 ms missing; shorten the text or lengthen the demonstration',
      'unusable voice-audio:broken_voice voice/broken_voice.wav (the WAV was changed)',
      `needs_rerecording segment again: 5000 ms missing; krate-demo run "${project.dir}" --host <exe> --segment again`,
    ]);
  });

  it('no narration problem: exactly the text of before', async () => {
    await expectAdded(await buildNarrationProject(temp.path), []);
  });

  it('a missing voice, a stale voice and a missing recording keep their artifact lines only', async () => {
    const project = await buildNarrationProject(temp.path, [
      { id: 'gone', voice: { state: 'missing' } }, { id: 'old', voice: { state: 'stale' } }, { id: 'bare', recording: false },
    ]);
    await expectAdded(project, []);
    const lines = await statusLines(project);
    expect(lines).toContain('not-recorded voice-audio:gone_voice');
    expect(lines.some((l) => l.startsWith('stale voice-audio:old_voice '))).toBe(true);
    expect(lines).toContain('not-recorded execution-log:bare');
  });
});

describe('status when the narration cannot be checked', () => {
  /** With a good demo.json this project has a fit line and an unusable voice. */
  const build = (): Promise<NarrationTestProject> => buildNarrationProject(temp.path, [
    { id: 'again', voice: { durationMs: 9700 } }, { id: 'broken', voice: { state: 'unusable' } },
  ]);

  it('unreadable demo.json', async () => {
    const project = await build();
    fs.writeFileSync(project.paths.demo, '{ "segments": [\n');
    await expectAdded(project, ['narration not checked: demo.json is not JSON in UTF-8; run krate-demo validate']);
  });

  it('another schemaVersion is named before the schema is asked', async () => {
    const project = await build();
    fs.writeFileSync(project.paths.demo, '{ "schemaVersion": 2, "segments": 1 }\n');
    await expectAdded(project, [
      'narration not checked: demo.json has schemaVersion 2, this build reads 1; run krate-demo validate',
    ]);
  });

  it('a demo.json that fails its schema', async () => {
    const project = await build();
    const { demo } = await project.open();
    fs.writeFileSync(project.paths.demo, JSON.stringify({ ...demo, title: 7 }));
    await expectAdded(project, [
      'narration not checked: demo.json fails its schema at /title: must be string; run krate-demo validate',
    ]);
  });

  it('no demo.json: nothing added', async () => {
    const project = await build();
    fs.rmSync(project.paths.demo);
    await expectAdded(project, []);
    expect((await statusLines(project)).some((l) => l.startsWith('missing demo-file '))).toBe(true);

    // The same in a project that never had one.
    const dir = path.join(temp.path, 'new');
    const quiet = { cwd: temp.path, env: project.env, stdout: () => undefined, stderr: () => undefined };
    expect(await runCli(['init', dir, '--module', project.module], quiet)).toBe(0);
    await expectAdded({ ...project, dir }, []);
  });

  it('an execution log that cannot be read: one line, and status still exits 0', async () => {
    const project = await build();
    const relative = expectedPath('execution-log', 'again');
    fs.writeFileSync(path.join(project.dir, relative), 'not\na log\n');
    await (await project.open()).pm.record({ kind: 'execution-log', key: 'again', path: relative });
    const { head, summary } = await artifactText(project);
    const lines = await statusLines(project);
    expect(lines).toHaveLength(head.length + 2);
    expect(lines.at(-2)).toMatch(/^narration not checked: execution-log\.json is not JSON: /);
    expect(lines.at(-1)).toBe(summary);
  });
});

describe('SC-011', () => {
  it('one text edited: what goes stale', async () => {
    const project = await buildNarrationProject(temp.path);
    const importer = createNarrationImporter();
    const opened = await project.open();
    await importer.buildNarrationTrack(opened, await importer.fit(opened));
    for (const kind of ['subtitles', 'assembly-config', 'final-video'] as const) {
      const relative = expectedPath(kind, undefined);
      fs.mkdirSync(path.dirname(path.join(project.dir, relative)), { recursive: true });
      // `status` reads the assembly: one that is no assembly would be stale from the start (Phase 15 FR-071).
      fs.writeFileSync(path.join(project.dir, relative), kind === 'assembly-config'
        ? standInAssembly(readSnapshot(project.paths.snapshot).plugin) : `${kind}\n`);
      await opened.pm.record({ kind, path: relative });
    }

    /** `<state> <id>` of every artifact line. */
    const states = async (): Promise<readonly string[]> =>
      (await statusLines(project)).slice(1, -1).map((l) => l.split(' ').slice(0, 2).join(' '));
    const before = await states();
    expect(before.filter((l) => !l.startsWith('current '))).toEqual([]);

    // Not validated again, so the report goes stale too.
    const { demo } = opened;
    fs.writeFileSync(project.paths.demo, JSON.stringify({
      ...demo,
      narration: demo.narration.map((n) => (n.demoSegmentId === 'second' ? { ...n, text: 'Another text.' } : n)),
    }));

    const changed = new Map([
      ['demo-file', 'modified'], ['validation-report', 'stale'], ['voice-audio:second_voice', 'stale'],
      ['narration-track', 'stale'], ['subtitles', 'stale'], ['assembly-config', 'stale'], ['final-video', 'stale'],
    ]);
    expect(await states()).toEqual(before.map((line) => {
      const id = line.slice('current '.length);
      return `${changed.get(id) ?? 'current'} ${id}`;
    }));
    // Not vacuous: every changed item was listed before.
    expect([...changed.keys()].filter((id) => !before.includes(`current ${id}`))).toEqual([]);
  });
});
