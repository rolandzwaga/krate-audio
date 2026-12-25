// SC-002, readiness and recordings, over both render commands (specs/krate-demo-phase15/tasks.md T061; plan section 7.2;
// FR-002 under the lock, FR-004, FR-005, FR-063 with R3): what `export` refuses and `preview` only prints, and what both
// refuse. Every refusal here comes after the lock was taken, so an unchanged project means equal contents (tasks.md
// correction 6).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import type { AssemblyCommandDeps } from '../../src/cli/assembly-inputs.ts';
import { exportCommand } from '../../src/cli/export.ts';
import { previewCommand } from '../../src/cli/preview.ts';
import { runCli } from '../../src/cli/run.ts';
import type { ExitCode } from '../../src/cli/run.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-ready-');

const COMMANDS = { preview: previewCommand, export: exportCommand } as const;
type Command = keyof typeof COMMANDS;
const BOTH = ['preview', 'export'] as const;

interface Outcome { readonly code: ExitCode; readonly out: readonly string[]; readonly err: readonly string[] }

const linesOf = (text: string): readonly string[] => text.split('\n').slice(0, -1);

/** Through `runCli`, or with `deps` the command itself, which alone takes the seams (tasks.md correction 7). */
async function run(project: AssemblyTestProject, command: Command, deps?: AssemblyCommandDeps): Promise<Outcome> {
  const io = project.io();
  const code = await (deps === undefined ? runCli([command, project.dir], io) : COMMANDS[command]([project.dir], io, deps));
  return { code, out: linesOf(io.out()), err: linesOf(io.err()) };
}

/** Exit 1 with nothing on stdout and no changed file. Gives the lines of stderr. */
async function refused(project: AssemblyTestProject, command: Command): Promise<readonly string[]> {
  const before = project.snapshotOfFiles('contents');
  const { code, out, err } = await run(project, command);
  expect({ code, out }, err.join('\n')).toEqual({ code: 1, out: [] });
  expect(project.snapshotOfFiles('contents')).toEqual(before);
  return err;
}

/** A preview over the fake FFmpeg that exits 0. Gives the lines after those about the video, whose first is its path. */
async function previewed(project: AssemblyTestProject): Promise<readonly string[]> {
  const { code, out, err } = await run(project, 'preview', project.deps(fakeFfmpeg()));
  expect({ code, err }).toEqual({ code: 0, err: [] });
  const video = out.indexOf('video: render/preview.mp4');
  const last = out.findIndex((line) => line.startsWith('FFmpeg: '));
  expect(video).toBeGreaterThan(-1);
  expect(last).toBeGreaterThan(video);
  expect(fs.existsSync(path.join(project.dir, 'render', 'preview.mp4'))).toBe(true);
  return out.slice(last + 1);
}

describe('narrations that are not ready (FR-004, FR-005)', () => {
  it('a missing, a stale and a non-fitting one: export refuses with the lines of readiness, preview prints them', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [
      { id: 'gone', voice: { state: 'missing' } },
      { id: 'old', voice: { state: 'stale' } },
      { id: 'long', voice: { durationMs: 15_700 } },
      { id: 'good' },
    ] });
    const { exportRefusals } = await createNarrationImporter().readiness(await project.open());
    const importVoice = `run krate-demo import-voice "${project.dir}" --from <dir>`;
    expect(exportRefusals).toEqual([
      `segment gone: voice file gone_voice is missing; ${importVoice}`,
      `segment old: voice file old_voice is stale: the text changed since the import; ${importVoice}, `
        + 'with --confirm-text old_voice if the old recording still fits the new text',
      expect.stringMatching(/^segment long: its narration does not fit, /),
    ]);

    expect(await refused(project, 'export')).toEqual(exportRefusals);
    expect(await previewed(project)).toEqual(exportRefusals);
  });
});

describe('recordings that are not current (FR-005, FR-063)', () => {
  it.each(BOTH)('%s names the one segment that is not recorded', async (command) => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }, { id: 'two', recording: false }] });
    expect(await refused(project, command)).toEqual([expect.stringMatching(/^segment two: .*not-recorded/)]);
  });

  it.each(BOTH)('%s names a changed MKV and a deleted WAV of two segments whose logs are current', async (command) => {
    const project = await buildAssemblyProject(temp.path);
    await project.replaceRecording('first', 'video', 'changed');
    await project.replaceRecording('third', 'audio', 'deleted');
    const { pm } = await project.open();
    const logs = (await pm.status()).lines.filter((l) => l.kind === 'execution-log');
    expect(logs.map((l) => [l.key, l.state])).toEqual([['first', 'current'], ['second', 'current'], ['third', 'current']]);

    const run = `run krate-demo run "${project.dir}" --host <exe> --segment`;
    expect(await refused(project, command)).toEqual([
      `segment first: screen-recording is modified; ${run} first`, `segment third: plugin-audio is missing; ${run} third`]);
  });
});

describe('a removed segment that is still recorded (FR-063, R3)', () => {
  it('export refuses for it alone and names the run that forgets it, preview prints the line', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'kept' }, { id: 'removed' }] });
    await project.editDemo((demo) => ({ ...demo, segments: demo.segments.slice(0, 1), narration: demo.narration.slice(0, 1),
      targetDurationMs: 5000 }));
    expect((await createNarrationImporter().readiness(await project.open())).exportRefusals).toEqual([]);

    const line = 'segment removed: removed from demo.json but still recorded; '
      + `run krate-demo run "${project.dir}" --host <exe> --segment kept`;
    expect(await refused(project, 'export')).toEqual([line]);
    expect(await previewed(project)).toEqual([line]);
  });

  it('once run has forgotten its log, export works although its voice file is still recorded', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'kept' }, { id: 'removed' }] });
    await project.editDemo((demo) => ({ ...demo, segments: demo.segments.slice(0, 1), narration: demo.narration.slice(0, 1),
      targetDurationMs: 5000 }));
    const { pm } = await project.open();
    for (const kind of ['execution-log', 'plugin-audio', 'screen-recording'] as const) await pm.forget({ kind, key: 'removed' });
    expect(pm.entries().filter((e) => e.kind === 'voice-audio').map((e) => e.key)).toEqual(['kept_voice', 'removed_voice']);

    const { code, err } = await run(project, 'export', project.deps(fakeFfmpeg()));
    expect({ code, err }).toEqual({ code: 0, err: [] });
  });
});

describe('a snapshot replaced between the first load and the lock (FR-002)', () => {
  const CASES = BOTH.flatMap((command) => [
    { command, how: 'and recorded in the manifest', record: true, names: 'validation-report is stale' },
    { command, how: 'only on disk', record: false, names: 'plugin-metadata is modified' },
  ]);

  it.each(CASES)('$command, $how: names krate-demo validate and changes nothing more', async ({ command, record, names }) => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }] });
    // `locate` cannot wait, so the replacement is made now, taken back, and put in place there at once.
    const files = [project.paths.snapshot, path.join(project.dir, 'project.json')];
    const read = (): readonly Buffer[] => files.map((file) => fs.readFileSync(file));
    const write = (contents: readonly Buffer[]): void => {
      for (const [i, data] of contents.entries()) fs.writeFileSync(files[i] ?? '', data);
    };
    const original = read();
    await project.editSnapshot((s) => ({ ...s, plugin: { ...s.plugin, vendor: 'Another Vendor' } }), { record });
    const replacement = read();
    write(original);

    const fake = fakeFfmpeg();
    const replaced: unknown[] = []; // the project's files once the first load has accepted them
    const { code, out, err } = await run(project, command, project.deps(fake, {
      locate: (env, exists) => {
        write(replacement);
        replaced.push(project.snapshotOfFiles('contents'));
        return locateTools(env, exists);
      },
    }));

    expect({ code, out }, err.join('\n')).toEqual({ code: 1, out: [] });
    expect(err).toHaveLength(1);
    expect(err[0]).toContain(names);
    expect(err[0]).toContain('krate-demo validate');
    expect(fake.calls).toEqual([]);
    expect(replaced).toEqual([project.snapshotOfFiles('contents')]);
  });
});
