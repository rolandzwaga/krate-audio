// `krate-demo export` (specs/krate-demo-phase15/tasks.md T050; plan section 2.1, steps 8 to 12; SC-004, SC-031 and the
// gate half of SC-028; FR-004, FR-006, FR-010, FR-011, FR-062, FR-071), on a real project with the real narration
// importer and the fake FFmpeg.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import { AssemblyError } from '../../src/assembly/errors.ts';
import type { AssemblyCommandDeps } from '../../src/cli/assembly-inputs.ts';
import { exportCommand } from '../../src/cli/export.ts';
import { runCli } from '../../src/cli/run.ts';
import type { ExitCode } from '../../src/cli/run.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import { nodeNarrationFs } from '../../src/narration/wav-writer.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import type { ArtifactKind, StatusReport, StatusState } from '../../src/project/index.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-export-');

const ONE = { segments: [{ id: 'one', contentMs: 2000, voice: { durationMs: 1200 } }] } as const;
/** What an export makes, in FR-010's order. */
const MADE = ['narration-track', 'subtitles', 'assembly-config', 'final-video'] as const;
type Made = (typeof MADE)[number];

const TRACK = 'media/narration.wav';
const SUBTITLES = 'media/subtitles.srt';
const ASSEMBLY = 'render/assembly.json';
const VIDEO = 'render/final-demo.mp4';

const file = (project: AssemblyTestProject, relative: string): string => path.join(project.dir, ...relative.split('/'));
const textOf = (project: AssemblyTestProject, relative: string): string => fs.readFileSync(file(project, relative), 'utf8');
const hashOf = (project: AssemblyTestProject, relative: string): string =>
  sha256Hex(fs.readFileSync(file(project, relative)));

const statusOf = async (project: AssemblyTestProject): Promise<StatusReport> => (await project.open()).pm.status();

async function statesOf(project: AssemblyTestProject): Promise<Record<Made, StatusState | undefined>> {
  const { lines } = await statusOf(project);
  const state = (kind: Made): StatusState | undefined => lines.find((l) => l.kind === kind)?.state;
  return { 'narration-track': state('narration-track'), subtitles: state('subtitles'),
    'assembly-config': state('assembly-config'), 'final-video': state('final-video') };
}

const ALL_CURRENT = { 'narration-track': 'current', subtitles: 'current', 'assembly-config': 'current',
  'final-video': 'current' } as const;

/** The made kinds that project.json holds at this moment, in FR-010's order. */
function recordedNow(project: AssemblyTestProject): readonly Made[] {
  const { artifacts } = JSON.parse(textOf(project, 'project.json')) as { readonly artifacts: readonly { readonly kind: ArtifactKind }[] };
  return MADE.filter((kind) => artifacts.some((a) => a.kind === kind));
}

/** A file put in place, or a tool call, with what was recorded by then. */
interface Step { readonly what: string; readonly recorded: readonly Made[] }

interface Outcome {
  readonly code: ExitCode; readonly out: string; readonly err: string;
  readonly fake: FakeFfmpeg;
  readonly steps: readonly Step[];
  /** The files put in place, in order. */
  readonly written: readonly string[];
}

/** One `export`; every file it puts in place and every tool call goes into one log. */
async function exportOf(project: AssemblyTestProject, fake: FakeFfmpeg = fakeFfmpeg()): Promise<Outcome> {
  const steps: Step[] = [];
  const written: string[] = [];
  const note = (what: string): void => {
    steps.push({ what, recorded: recordedNow(project) });
  };
  const rename = async (from: string, to: string): Promise<void> => {
    const relative = path.relative(project.dir, to).replaceAll('\\', '/');
    written.push(relative);
    note(`write ${relative}`);
    await fs.promises.rename(from, to);
  };
  const logged: FakeFfmpeg = { ...fake, run: (job, clock) => {
    const before = fake.calls.length;
    const end = fake.run(job, clock);
    note(`call ${fake.calls[before]?.kind ?? 'none'}`);
    return end;
  } };
  const deps: AssemblyCommandDeps = project.deps(logged, {
    fs: { ...nodeRenderFs, rename },
    createNarration: () => createNarrationImporter({ fs: { ...nodeNarrationFs, rename } }),
  });
  const io = project.io();
  const code = await exportCommand([project.dir], io, deps);
  return { code, out: io.out(), err: io.err(), fake, steps, written };
}

const renders = ({ fake }: Outcome): number => fake.callsOf('render').length;

/** A project with a finished export. */
async function exported(options: Parameters<typeof buildAssemblyProject>[1] = ONE): Promise<AssemblyTestProject> {
  const project = await buildAssemblyProject(temp.path, options);
  const outcome = await exportOf(project);
  expect({ code: outcome.code, err: outcome.err }).toEqual({ code: 0, err: '' });
  return project;
}

function expectUpToDate(outcome: Outcome): void {
  expect({ code: outcome.code, out: outcome.out, err: outcome.err }).toEqual({ code: 0, out: 'up to date\n', err: '' });
  expect(outcome.fake.calls).toEqual([]);
}

/** The lines of `krate-demo status`, which exits 0 and leaves every file as it was. */
async function printedStatus(project: AssemblyTestProject): Promise<readonly string[]> {
  const before = project.snapshotOfFiles('full');
  const io = project.io();
  expect(await runCli(['status', project.dir], io)).toBe(0);
  expect(io.err()).toBe('');
  expect(project.snapshotOfFiles('full')).toEqual(before);
  return io.out().trimEnd().split('\n');
}

function countsOf(lines: readonly string[]): Record<'current' | 'modified' | 'stale', number> {
  const summary = lines.find((l) => l.startsWith('summary: ')) ?? '';
  const count = (state: string): number => Number(new RegExp(`\\b${state} (\\d+)`).exec(summary)?.[1]);
  return { current: count('current'), modified: count('modified'), stale: count('stale') };
}

describe('the steps (SC-004)', () => {
  it('a first export makes the track, the subtitles, the assembly and the video, each recorded before the next', async () => {
    const project = await buildAssemblyProject(temp.path);
    expect(recordedNow(project)).toEqual([]);
    const sources = (): unknown => project.snapshotOfFiles('contents')
      .filter((e) => ![TRACK, SUBTITLES, ASSEMBLY, VIDEO, 'project.json'].includes(e.path));
    const before = sources();

    const outcome = await exportOf(project);
    expect({ code: outcome.code, err: outcome.err }).toEqual({ code: 0, err: '' });
    const writes = outcome.steps.filter((s) => s.what.startsWith('write ') || s.what === 'call render');
    expect(writes).toEqual([
      { what: `write ${TRACK}`, recorded: [] },
      { what: `write ${SUBTITLES}`, recorded: MADE.slice(0, 1) },
      { what: `write ${ASSEMBLY}`, recorded: MADE.slice(0, 2) },
      { what: 'call render', recorded: MADE.slice(0, 3) },
      { what: `write ${VIDEO}`, recorded: MADE.slice(0, 3) },
    ]);
    const calls = outcome.steps.filter((s) => s.what.startsWith('call '));
    expect(calls[0]).toEqual({ what: 'call version', recorded: MADE.slice(0, 3) });
    // The check comes before the video is in place.
    expect(outcome.steps.slice(-3).map((s) => s.what)).toEqual(['call probe', 'call full decode', `write ${VIDEO}`]);

    expect(await statesOf(project)).toEqual(ALL_CURRENT);
    expect(textOf(project, SUBTITLES)).toMatch(/^1\n00:00:03,500 --> /); // the opening title and the lead-in
    expect(sources(), 'recordings, logs, voices and demo.json are only read').toEqual(before);
  });

  it('prints the progress, then the facts of the video', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const lines = (await exportOf(project)).out.trimEnd().split('\n');
    expect(lines.filter((l) => l.startsWith('rendering ')).at(-1)).toBe('rendering 100 %');
    expect(lines.filter((l) => !l.startsWith('rendering ')).map((l) => l.split(':')[0]))
      .toEqual(['video', 'duration', 'loudness', 'true peak', 'gains', 'FFmpeg']);
    expect(lines).toContain(`video: ${VIDEO}`);
    expect(lines).toContain('duration: 9.0 s');
  });

  it('a second export in a row starts no tool and writes nothing', async () => {
    const project = await exported();
    const before = project.snapshotOfFiles('contents');
    const outcome = await exportOf(project);
    expectUpToDate(outcome);
    expect(outcome.written).toEqual([]);
    expect(project.snapshotOfFiles('contents')).toEqual(before);
  });

  it('a changed closing line gives exactly one render, and no new track or subtitles', async () => {
    const project = await exported();
    const video = hashOf(project, VIDEO);
    const kept = (): unknown => project.snapshotOfFiles('contents')
      .filter((e) => ![ASSEMBLY, VIDEO, 'project.json', 'render-configuration.json'].includes(e.path));
    const before = kept();
    project.writeSettings({ schemaVersion: 1, closingLines: ['Another line'] });

    const outcome = await exportOf(project);
    expect(outcome.code, outcome.err).toBe(0);
    expect(renders(outcome)).toBe(1);
    expect(outcome.written).toEqual([ASSEMBLY, VIDEO]);
    expect(textOf(project, ASSEMBLY)).toContain('Another line');
    expect(hashOf(project, VIDEO)).not.toBe(video);
    expect(kept()).toEqual(before);
    expect(await statesOf(project)).toEqual(ALL_CURRENT);
    expectUpToDate(await exportOf(project));
  });

  it('a voice of another length makes everything again', async () => {
    const project = await exported();
    await project.replaceVoice('one', 1500);
    const outcome = await exportOf(project);
    expect(outcome.code, outcome.err).toBe(0);
    expect(outcome.written).toEqual([TRACK, SUBTITLES, ASSEMBLY, VIDEO]);
    expect(renders(outcome)).toBe(1);
    expect(await statesOf(project)).toEqual(ALL_CURRENT);
  });
});

describe('what is current already is left alone', () => {
  it.each(['missing', 'modified'] as const)('a current assembly with a %s video: only the render', async (state) => {
    const project = await exported();
    const video = hashOf(project, VIDEO);
    if (state === 'missing') fs.rmSync(file(project, VIDEO));
    else fs.appendFileSync(file(project, VIDEO), 'edited');
    expect(await statesOf(project)).toEqual({ ...ALL_CURRENT, 'final-video': state });

    const outcome = await exportOf(project);
    expect(outcome.code, outcome.err).toBe(0);
    expect(outcome.written).toEqual([VIDEO]);
    expect(renders(outcome)).toBe(1);
    expect(hashOf(project, VIDEO)).toBe(video);
    expect(await statesOf(project)).toEqual(ALL_CURRENT);
  });

  it('subtitles that someone edited are written again, without a render', async () => {
    const project = await exported();
    const subtitles = textOf(project, SUBTITLES);
    fs.appendFileSync(file(project, SUBTITLES), 'edited\n');
    const outcome = await exportOf(project);
    expectUpToDate(outcome);
    expect(outcome.written).toEqual([SUBTITLES]);
    expect(textOf(project, SUBTITLES)).toBe(subtitles);
    expect(await statesOf(project)).toEqual(ALL_CURRENT);
  });

  it('a title that differs only in spaces makes the assembly stale but gives the same bytes: no render', async () => {
    const project = await exported();
    await project.editDemo((demo) => ({ ...demo, title: demo.title.replace(' ', '  ') }));
    expect(await statesOf(project)).toMatchObject({ 'assembly-config': 'stale', 'final-video': 'stale' });
    expectUpToDate(await exportOf(project));
    expect(await statesOf(project)).toEqual(ALL_CURRENT);
  });

  it('a removed render folder is made again', async () => {
    const project = await exported();
    fs.rmSync(file(project, 'render'), { recursive: true });
    const outcome = await exportOf(project);
    expect(outcome.code, outcome.err).toBe(0);
    expect(outcome.written).toEqual([ASSEMBLY, VIDEO]);
    expect(await statesOf(project)).toEqual(ALL_CURRENT);
  });
});

describe('a render that fails', () => {
  it('leaves the assembly recorded and the old video in place; the next export renders again', async () => {
    const project = await exported();
    const video = hashOf(project, VIDEO);
    project.writeSettings({ schemaVersion: 1, closingLines: ['Another line'] });

    const failed = await exportOf(project, fakeFfmpeg({ on: { render: () => ({ exitCode: 1, stderrTail: 'scripted\n' }) } }));
    expect(failed.code).toBe(4);
    expect(failed.err).toMatch(/^krate-demo export: tool_failed: /);
    expect(failed.out).not.toContain('video: ');
    expect(hashOf(project, VIDEO)).toBe(video);
    expect(await statesOf(project)).toEqual({ ...ALL_CURRENT, 'final-video': 'stale' });

    const next = await exportOf(project);
    expect(next.code, next.err).toBe(0);
    expect(next.written).toEqual([VIDEO]);
    expect(renders(next)).toBe(1);
    expect(await statesOf(project)).toEqual(ALL_CURRENT);
  });
});

describe('the refusals of step 8 (FR-004)', () => {
  it('prints every line of the importer and every removed segment, and writes nothing', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [
      { id: 'one', contentMs: 2000, voice: { state: 'missing' } },
      { id: 'two', contentMs: 2000, voice: { state: 'stale', durationMs: 1000 } },
      { id: 'gone', contentMs: 2000, voice: { durationMs: 1000 } },
    ] });
    await project.editDemo((demo) => ({ ...demo, segments: demo.segments.slice(0, 2), narration: demo.narration.slice(0, 2),
      targetDurationMs: 4000 }));
    const { exportRefusals } = await createNarrationImporter().readiness(await project.open());
    expect(exportRefusals).toHaveLength(2);
    const before = project.snapshotOfFiles('contents');

    const outcome = await exportOf(project);
    expect({ code: outcome.code, out: outcome.out }).toEqual({ code: 1, out: '' });
    const lines = outcome.err.trimEnd().split('\n');
    expect(lines.slice(0, -1)).toEqual(exportRefusals);
    expect(lines.at(-1)).toMatch(/^segment gone: removed from demo\.json but still recorded; run krate-demo run .* --segment one$/);
    expect(outcome.steps).toEqual([]);
    expect(project.snapshotOfFiles('contents')).toEqual(before);
  });
});

describe('status between a changed setting and the next export', () => {
  /** The stale artifacts name the setting, the counts move by exactly their number, and one export makes all current. */
  async function expectStaleThenRendered(project: AssemblyTestProject, setting: string, stale: readonly Made[],
    change: () => void | Promise<void>): Promise<void> {
    const before = countsOf(await printedStatus(project));
    expect(before.stale).toBe(0);
    await change();
    const lines = await printedStatus(project);
    for (const kind of MADE) {
      const line = lines.find((l) => l.split(' ')[1] === kind) ?? '';
      if (stale.includes(kind)) {
        expect(line.startsWith('stale '), line).toBe(true);
        expect(line).toContain(setting);
      } else {
        expect(line).toBe(`current ${kind} ${expectedPath(kind, undefined)}`);
      }
    }
    expect(countsOf(lines)).toEqual({ ...before, current: before.current - stale.length, stale: stale.length });

    const outcome = await exportOf(project);
    expect(outcome.code, outcome.err).toBe(0);
    expect(renders(outcome)).toBe(1);
    expect(outcome.written).toEqual(stale.map((kind) => expectedPath(kind, undefined)));
    expect(countsOf(await printedStatus(project))).toEqual(before);
  }

  it('closingLines: the assembly and the video', async () => {
    const project = await exported();
    await expectStaleThenRendered(project, 'closingLines', ['assembly-config', 'final-video'], () => {
      project.writeSettings({ schemaVersion: 1, closingLines: ['Another line'] });
    });
  });

  it('openingTitleMs: the subtitles too, whose times move', async () => {
    const project = await exported();
    expect(textOf(project, SUBTITLES)).toMatch(/^1\n00:00:03,000 --> /);
    await expectStaleThenRendered(project, 'openingTitleMs', ['subtitles', 'assembly-config', 'final-video'], () => {
      project.writeSettings({ schemaVersion: 1, openingTitleMs: 2000 });
    });
    expect(textOf(project, SUBTITLES)).toMatch(/^1\n00:00:02,000 --> /);
  });

  it('the vendor in the snapshot: the assembly and the video', async () => {
    const project = await exported();
    await expectStaleThenRendered(project, 'closingLines', ['assembly-config', 'final-video'], async () => {
      await project.editSnapshot((s) => ({ ...s, plugin: { ...s.plugin, vendor: 'Another Vendor' } }), { record: true });
      await project.editDemo((demo) => demo); // validates again
    });
    expect(textOf(project, ASSEMBLY)).toContain('Another Vendor');
  });

  it('drawSubtitles false: the SRT file stays current and is not written again (SC-028)', async () => {
    const project = await exported();
    const subtitles = hashOf(project, SUBTITLES);
    await expectStaleThenRendered(project, 'drawSubtitles', ['assembly-config', 'final-video'], () => {
      project.writeSettings({ schemaVersion: 1, drawSubtitles: false });
    });
    expect(hashOf(project, SUBTITLES)).toBe(subtitles);
    expect(JSON.parse(textOf(project, ASSEMBLY))).toMatchObject({ settings: { drawSubtitles: false } });
  });

  it('a file that only repeats the defaults changes no state and gives no render', async () => {
    const project = await exported();
    const before = await printedStatus(project);
    const { name, vendor } = project.snapshot.plugin;
    project.writeSettings({ schemaVersion: 1, openingTitleMs: 3000, closingLines: [name, vendor], drawSubtitles: true });
    expect(await printedStatus(project)).toEqual(before);
    expectUpToDate(await exportOf(project));
  });

  it('an invalid file: one line says so and the states stay; export refuses it', async () => {
    const project = await exported();
    const before = await printedStatus(project);
    project.writeSettings({ schemaVersion: 1, openingTitleMs: -1 });
    const lines = await printedStatus(project);
    expect(lines.filter((l) => l.startsWith('assembly settings not checked:'))).toHaveLength(1);
    expect(lines.filter((l) => !l.startsWith('assembly settings not checked:'))).toEqual(before);
    expect(await exportOf(project)).toMatchObject({ code: 2, steps: [] });
  });
});

describe('a recorded assembly this build cannot read (SC-031)', () => {
  const version2 = (text: string): string => JSON.stringify({ ...(JSON.parse(text) as object), schemaVersion: 2 });

  it.each([
    ['version 2', version2, 'schemaVersion 2, this build reads 1'],
    ['text that is not JSON', () => '{ "schemaVersion": 1, nonsense', 'cannot be read'],
  ] as const)('%s: status gives the reason, export overwrites it and renders exactly once', async (_name, replace, reason) => {
    const project = await exported();
    const assembly = textOf(project, ASSEMBLY);
    fs.writeFileSync(file(project, ASSEMBLY), replace(assembly));
    const lines = await printedStatus(project);
    for (const kind of ['assembly-config', 'final-video']) {
      const line = lines.find((l) => l.split(' ')[1] === kind) ?? '';
      expect(line.startsWith('stale '), line).toBe(true);
      expect(line).toContain(reason);
    }

    const outcome = await exportOf(project);
    expect({ code: outcome.code, err: outcome.err }).toEqual({ code: 0, err: '' });
    expect(renders(outcome)).toBe(1);
    expect(outcome.written).toEqual([ASSEMBLY, VIDEO]);
    expect(textOf(project, ASSEMBLY)).toBe(assembly);
    expect(await statesOf(project)).toEqual(ALL_CURRENT);
    expectUpToDate(await exportOf(project));
  });

  it('the renderer refuses the version 2 file and names both versions', async () => {
    const project = await exported();
    const video = hashOf(project, VIDEO);
    fs.writeFileSync(file(project, ASSEMBLY), version2(textOf(project, ASSEMBLY)));
    const fake = fakeFfmpeg();
    const error: unknown = await createVideoCompositor({ run: fake.run }).render({
      projectDir: project.dir, assemblyPath: ASSEMBLY, outputPath: VIDEO, env: project.toolsEnv,
      tools: { ffmpeg: 'ffmpeg.exe', ffprobe: 'ffprobe.exe' }, signal: new AbortController().signal,
      onProgress: () => undefined,
    }).then(() => null, (reason: unknown) => reason);
    if (!(error instanceof AssemblyError)) throw new Error(`no AssemblyError but ${String(error)}`);
    expect(error.code).toBe('assembly_version');
    expect(error.message).toContain('schemaVersion 2, this build reads 1');
    expect(fake.calls).toEqual([]);
    expect(hashOf(project, VIDEO)).toBe(video);
  });
});
