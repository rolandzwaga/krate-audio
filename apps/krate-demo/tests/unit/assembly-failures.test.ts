// SC-006 with R5, and the commands' half of SC-027 (specs/krate-demo-phase15/tasks.md T062; FR-008, FR-012, FR-013,
// FR-028, FR-049, FR-055): whatever fails in `export` or `preview`, the video of the run before stays as it was, and no
// work folder, lock or temporary file is left. On a real project, with the real importer and compositor over the fake
// FFmpeg. The stall timer itself is in assembly-ffmpeg.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { RenderFs } from '../../src/assembly/deps.ts';
import type { AssemblyErrorCode } from '../../src/assembly/errors.ts';
import type { AssemblyCommandDeps } from '../../src/cli/assembly-inputs.ts';
import { exportCommand } from '../../src/cli/export.ts';
import { previewCommand } from '../../src/cli/preview.ts';
import type { SignalSeam } from '../../src/cli/run-command.ts';
import { runCli } from '../../src/cli/run.ts';
import type { ExitCode } from '../../src/cli/run.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import { nodeNarrationFs } from '../../src/narration/wav-writer.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg, FakeFfmpegOptions } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-failures-');

const COMMANDS = [
  { command: 'export', start: exportCommand, video: 'render/final-demo.mp4', track: 'media/narration.wav',
    assembly: 'render/assembly.json' },
  { command: 'preview', start: previewCommand, video: 'render/preview.mp4', track: 'render/preview-narration.wav',
    assembly: 'render/preview-assembly.json' },
] as const;
type Command = (typeof COMMANDS)[number];

const WORK = 'render/.work';
const LOCK = 'execution/run.lock';

const file = (project: AssemblyTestProject, relative: string): string => path.join(project.dir, ...relative.split('/'));
const hashOf = (project: AssemblyTestProject, relative: string): string =>
  sha256Hex(fs.readFileSync(file(project, relative)));

/** What a command may only have while it runs. */
const leftovers = (project: AssemblyTestProject): readonly string[] => project.snapshotOfFiles('contents')
  .map((entry) => entry.path)
  .filter((p) => p === LOCK || p === WORK || p.startsWith(`${WORK}/`) || p.endsWith('.tmp'));

interface TestSignals extends SignalSeam { interrupt(): void }

function testSignals(): TestSignals {
  const onInterrupt = new Set<() => void>();
  return {
    on: (name, handler) => {
      if (name === 'SIGINT') onInterrupt.add(handler);
    },
    off: (name, handler) => {
      if (name === 'SIGINT') onInterrupt.delete(handler);
    },
    interrupt: () => {
      for (const handler of [...onInterrupt]) handler();
    },
  };
}

interface Fault { readonly ffmpeg?: FakeFfmpegOptions; readonly deps?: AssemblyCommandDeps }
interface Outcome { readonly code: ExitCode; readonly out: string; readonly err: string; readonly fake: FakeFfmpeg }

async function run({ start }: Command, project: AssemblyTestProject, fault: Fault = {},
  signals: SignalSeam = testSignals()): Promise<Outcome> {
  const fake = fakeFfmpeg(fault.ffmpeg);
  const io = project.io({ signals });
  const code = await start([project.dir], io, project.deps(fake, fault.deps));
  return { code, out: io.out(), err: io.err(), fake };
}

/** A project with a finished video. */
async function finished(command: Command): Promise<AssemblyTestProject> {
  const project = await buildAssemblyProject(temp.path,
    { segments: [{ id: 'one', contentMs: 2000, voice: { durationMs: 1200 } }] });
  const { code, err } = await run(command, project);
  expect({ code, err }).toEqual({ code: 0, err: '' });
  return project;
}

/** The same, then changed so that the next run writes every file again, with other contents. */
async function changedAfter(command: Command): Promise<AssemblyTestProject> {
  const project = await finished(command);
  await project.replaceVoice('one', 1500);
  return project;
}

function systemError(code: string, text: string): Error {
  return Object.assign(new Error(`${code}: ${text}`), { code });
}

/** The disk gets full in the middle of the file called `name`, or of the temporary file that would become it. */
function fullDisk(base: RenderFs, name: string): RenderFs {
  const fills = (target: string, data: string | Uint8Array): boolean =>
    path.basename(target).startsWith(name) && data.length > 0;
  const full = (): Error => systemError('ENOSPC', 'no space left on device, write');
  return {
    ...base,
    writeFile: async (target, data) => {
      if (!fills(target, data)) return base.writeFile(target, data);
      await base.writeFile(target, data.slice(0, Math.ceil(data.length / 2)));
      throw full();
    },
    append: async (target, data) => {
      if (!fills(target, data)) return base.append(target, data);
      await base.append(target, data.subarray(0, Math.ceil(data.length / 2)));
      throw full();
    },
  };
}

/** The peak row is the commands' half of SC-027. */
interface Row {
  readonly name: string; readonly code: ExitCode; readonly error: AssemblyErrorCode;
  /** How many of these calls there were, which shows that the run failed at the intended step. */
  readonly encodes: number; readonly renders: number;
  readonly fault: (command: Command, project: AssemblyTestProject, signals: TestSignals) => Fault;
  /** A part of the error's text. Default: none is checked. */
  readonly says?: (command: Command) => string;
  /** Default: both. */
  readonly only?: Command['command'];
}

const ROWS: readonly Row[] = [
  { name: 'a render that exits 1', code: 4, error: 'tool_failed', encodes: 1, renders: 1,
    fault: () => ({ ffmpeg: { on: { render: () => ({ exitCode: 1, stderrTail: 'scripted failure\n' }) } } }),
    says: () => 'scripted failure' },
  { name: 'a failed check', code: 4, error: 'check_failed', encodes: 1, renders: 1,
    fault: () => ({ ffmpeg: { editProbe: (answer) => {
      for (const stream of answer.streams) if (stream['codec_type'] === 'video') stream['width'] = 642;
    } } }),
    says: () => 'the width is 642' },
  { name: 'an input changed during the render', code: 1, error: 'input_changed', encodes: 1, renders: 1,
    fault: (_command, project) => ({ ffmpeg: { on: { render: async () => {
      await project.replaceRecording('one', 'video', 'changed');
      return undefined;
    } } } }) },
  { name: 'a stall', code: 4, error: 'stalled', encodes: 1, renders: 1,
    fault: () => ({ ffmpeg: { on: { render: () => ({ ended: 'stalled' }) } } }) },
  { name: 'a stop by SIGINT', code: 5, error: 'stopped', encodes: 1, renders: 1,
    fault: (_command, _project, signals) => ({ ffmpeg: { on: { render: () => {
      signals.interrupt(); // the fake then ends the call as `stopped`
      return undefined;
    } } } }) },
  { name: 'a peak always over the limit', code: 4, error: 'peak_over_limit', encodes: 4, renders: 0,
    fault: () => ({ ffmpeg: { levels: { verify: [{ peakDb: 0.5 }] } } }) },
  { name: 'a failed write of the track', code: 4, error: 'write_failed', encodes: 0, renders: 0,
    fault: ({ track }) => ({ deps: {
      createNarration: () => createNarrationImporter({ fs: fullDisk(nodeNarrationFs, path.basename(track)) }),
    } }),
    says: ({ track }) => `${track} could not be written: ENOSPC` },
  { name: 'a failed write of the SRT file', code: 4, error: 'write_failed', encodes: 0, renders: 0, only: 'export',
    fault: () => ({ deps: { fs: fullDisk(nodeRenderFs, 'subtitles.srt') } }),
    says: () => 'subtitles.srt could not be written: ENOSPC' },
  { name: 'a failed write of the assembly', code: 4, error: 'write_failed', encodes: 0, renders: 0,
    fault: ({ assembly }) => ({ deps: { fs: fullDisk(nodeRenderFs, path.basename(assembly)) } }),
    says: ({ assembly }) => `${path.basename(assembly)} could not be written: ENOSPC` },
  { name: 'a failed write in the work folder', code: 4, error: 'write_failed', encodes: 0, renders: 0,
    fault: () => ({ deps: { fs: fullDisk(nodeRenderFs, 'mix.f32') } }),
    says: () => `${WORK}/mix.f32 could not be written: ENOSPC` },
  { name: 'a failed final rename', code: 4, error: 'write_failed', encodes: 1, renders: 1,
    fault: ({ video }) => ({ deps: { fs: { ...nodeRenderFs, rename: (from, to) =>
      (path.basename(to) === path.basename(video)
        ? Promise.reject(systemError('EPERM', 'operation not permitted, rename')) : nodeRenderFs.rename(from, to)) } } }),
    says: ({ video }) => `${video} could not be replaced: EPERM` },
];

describe.each(COMMANDS)('SC-006: $command', (command) => {
  it('without a fault, the run that the cases below make fail replaces the video', async () => {
    const project = await changedAfter(command);
    const old = hashOf(project, command.video);
    let during: readonly string[] = [];
    const { code, err } = await run(command, project, { ffmpeg: { on: { render: () => {
      during = leftovers(project);
      return undefined;
    } } } });
    expect({ code, err }).toEqual({ code: 0, err: '' });
    expect(hashOf(project, command.video)).not.toBe(old);
    expect(during).toEqual(expect.arrayContaining([LOCK, WORK, `${WORK}/graph.txt`]));
    expect(leftovers(project)).toEqual([]);
  });

  it.each(ROWS.filter(({ only }) => only === undefined || only === command.command))(
    '$name: exit $code, $error', async ({ code, error, encodes, renders, fault, says }) => {
      const project = await changedAfter(command);
      const old = hashOf(project, command.video);
      const signals = testSignals();

      const outcome = await run(command, project, fault(command, project, signals), signals);
      expect(outcome.code, outcome.err).toBe(code);
      expect(outcome.err.startsWith(`krate-demo ${command.command}: ${error}: `), outcome.err).toBe(true);
      expect(outcome.err).toContain(says?.(command) ?? '');
      expect(outcome.out).not.toContain('video: ');
      const { fake } = outcome;
      expect({ encodes: fake.callsOf('encode').length, renders: fake.callsOf('render').length }).toEqual({ encodes, renders });

      expect(hashOf(project, command.video)).toBe(old);
      expect(leftovers(project)).toEqual([]);
    });

  // For `export` this run is up to date, so no render is there to remove the folder.
  it('the work folder of a dead process is gone after the next command', async () => {
    const project = await finished(command);
    fs.mkdirSync(file(project, WORK));
    fs.writeFileSync(file(project, `${WORK}/mix.f32`), 'left behind');
    const { code, err, fake } = await run(command, project);
    expect({ code, err }).toEqual({ code: 0, err: '' });
    expect(fake.callsOf('render')).toHaveLength(command.command === 'export' ? 0 : 1);
    expect(leftovers(project)).toEqual([]);
  });
});

describe('FR-028: a log that this build cannot use', () => {
  interface LogRow {
    readonly name: string; readonly says: RegExp; readonly change: (project: AssemblyTestProject) => Promise<void>;
  }
  // `says` is the problem; the line then ends with the command that repairs it (Phase 16 FR-007).
  const LOGS: readonly LogRow[] = [
    { name: 'an execution log of version 2', says: /^segment two: execution-log\.json: schemaVersion 2, this build reads 1$/,
      change: (project) => project.writeLogVersion('two', 'log', 2) },
    { name: 'a capture record of version 2', says: /^segment two: the capture record .*schemaVersion 2, this build reads 1$/,
      change: (project) => project.writeLogVersion('two', 'capture', 2) },
    { name: 'no content range', says: /^segment two: .*no content range$/,
      change: (project) => project.dropFromLog('two', 'content') },
    { name: 'no latency', says: /^segment two: .*no latency$/,
      change: (project) => project.dropFromLog('two', 'latency') },
  ];

  it.each(COMMANDS.flatMap(({ command }) => LOGS.map((row) => ({ command, ...row }))))(
    '$command, $name: exit 1 with the segment', async ({ command, change, says }) => {
      const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }, { id: 'two' }] });
      await project.recordAssembled();
      await change(project);
      const before = project.snapshotOfFiles('contents');

      const io = project.io();
      expect(await runCli([command, project.dir], io)).toBe(1);
      const repair = `; run krate-demo run "${project.dir}" --host <exe> --segment two\n`;
      expect(io.err().endsWith(repair), io.err()).toBe(true);
      expect(io.err().slice(0, -repair.length)).toMatch(says);
      expect(io.out()).toBe('');
      expect(project.snapshotOfFiles('contents')).toEqual(before);
    });
});
