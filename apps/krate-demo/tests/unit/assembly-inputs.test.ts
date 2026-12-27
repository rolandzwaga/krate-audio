// What `preview` and `export` share, src/cli/assembly-inputs.ts (specs/krate-demo-phase15/tasks.md T032; plan sections
// 2.1, 3.11, 3.12; FR-002, FR-003, FR-007 to FR-009, FR-028, FR-063): on a real project, with a `work` of the test's own.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { DEFAULT_RENDER_SETTINGS } from '../../src/assembly/constants.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import { AssemblyError } from '../../src/assembly/errors.ts';
import type { RenderJob, RenderResult } from '../../src/assembly/index.ts';
import type { PublishingPreset } from '../../src/assembly/publishing.ts';
import { locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import {
  assemblyInputOf, recordingProblems, removedSegmentLines, renderWithProgress, resultLines, withAssemblyProject,
} from '../../src/cli/assembly-inputs.ts';
import type { AssemblyCommandDeps, ReadyProject } from '../../src/cli/assembly-inputs.ts';
import type { SignalSeam } from '../../src/cli/run-command.ts';
import type { CliIo, ExitCode } from '../../src/cli/run.ts';
import { EXPORT_USAGE } from '../../src/cli/usage.ts';
import { EngineError } from '../../src/engine/errors.ts';
import type { RunLock } from '../../src/engine/jobs.ts';
import { MetadataError } from '../../src/metadata/errors.ts';
import { NarrationError } from '../../src/narration/errors.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { ProjectError } from '../../src/project/index.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { TEST_RUN_ID } from '../helpers/engine-run-context.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-inputs-');

const ONE = { segments: [{ id: 'one' }] } as const;
/** A pid no process has (import-voice-cli.test.ts uses the same one). */
const DEAD_PID = 2147483644;
const SNAPSHOT = 'metadata/plugin-metadata.json';

type SignalName = Parameters<SignalSeam['on']>[0];

interface TestSignals extends SignalSeam {
  raise(name: SignalName): void;
  count(): number;
}

function testSignals(): TestSignals {
  const handlers = { SIGINT: new Set<() => void>(), SIGBREAK: new Set<() => void>() };
  return {
    on: (name, handler) => {
      handlers[name].add(handler);
    },
    off: (name, handler) => {
      handlers[name].delete(handler);
    },
    raise: (name) => {
      for (const handler of [...handlers[name]]) handler();
    },
    count: () => handlers.SIGINT.size + handlers.SIGBREAK.size,
  };
}

const file = (project: AssemblyTestProject, relative: string): string => path.join(project.dir, ...relative.split('/'));
const lockFile = (project: AssemblyTestProject): string => file(project, 'execution/run.lock');
const workFolder = (project: AssemblyTestProject): string => file(project, 'render/.work');

function writeLock(project: AssemblyTestProject, pid: number): void {
  const lock: RunLock = { schemaVersion: 1, runId: TEST_RUN_ID, pid, startedAt: '2026-12-20T10:00:00.000Z',
    commandLine: ['krate-demo', 'run'] };
  fs.writeFileSync(lockFile(project), JSON.stringify(lock));
}

function plantWorkFolder(project: AssemblyTestProject): void {
  fs.mkdirSync(workFolder(project), { recursive: true });
  fs.writeFileSync(path.join(workFolder(project), 'mix.f32'), 'left behind');
}

/** `locate` runs between the first load and the lock, so what it does is what another command does there. */
const beforeTheLock = (act: () => void): AssemblyCommandDeps => ({
  locate: (env, exists) => {
    act();
    return locateTools(env, exists);
  },
});

/** Makes the change, takes it back, and gives what puts it there again at once. */
async function prepared(project: AssemblyTestProject, files: readonly string[],
  change: () => Promise<void>): Promise<() => void> {
  const read = (): readonly (readonly [string, Buffer])[] => files.map((f) => [f, fs.readFileSync(file(project, f))]);
  const write = (contents: readonly (readonly [string, Buffer])[]): void => {
    for (const [name, data] of contents) fs.writeFileSync(file(project, name), data);
  };
  const before = read();
  await change();
  const after = read();
  write(before);
  return () => {
    write(after);
  };
}

interface Outcome { readonly code: ExitCode; readonly out: string; readonly err: string; readonly worked: number }

interface RunOptions {
  readonly command?: 'preview' | 'export';
  readonly extra?: readonly string[];
  readonly deps?: AssemblyCommandDeps;
  readonly io?: Partial<CliIo>;
  readonly work?: (ready: ReadyProject) => Promise<ExitCode>;
}

async function run(project: AssemblyTestProject, options: RunOptions = {}): Promise<Outcome> {
  const io = project.io({ signals: testSignals(), ...options.io });
  let worked = 0;
  const code = await withAssemblyProject(options.command ?? 'export', [project.dir, ...(options.extra ?? [])], io,
    options.deps ?? {}, (ready) => {
      worked += 1;
      return options.work?.(ready) ?? Promise.resolve(0);
    });
  return { code, out: io.out(), err: io.err(), worked };
}

/** What `work` is given. */
async function readyOf(project: AssemblyTestProject, deps: AssemblyCommandDeps = {}): Promise<ReadyProject> {
  const seen: ReadyProject[] = [];
  const outcome = await run(project, {
    deps,
    work: (ready) => {
      seen.push(ready);
      return Promise.resolve(0);
    },
  });
  const [ready] = seen;
  if (ready === undefined) throw new Error(`refused: ${outcome.err}`);
  return ready;
}

describe('the refusals, in the order of plan section 2.1', () => {
  interface Planted { extra: readonly string[]; tools: string | undefined; replaceSnapshot: boolean }
  interface Fault {
    readonly step: string; readonly code: ExitCode; readonly err: RegExp;
    readonly plant: (project: AssemblyTestProject, planted: Planted) => void | Promise<void>;
  }
  const FAULTS: readonly Fault[] = [
    { step: '1, the arguments', code: 2, err: /^krate-demo export: unexpected argument 'more'\nUsage: /,
      plant: (_project, planted) => {
        planted.extra = ['more'];
      } },
    { step: '2, the lock', code: 6, err: /^krate-demo export: precondition_failed: lock_held: .*\n$/,
      plant: (project) => {
        writeLock(project, process.pid);
      } },
    { step: '3, the project', code: 1,
      err: /^krate-demo export: E_INPUT_NOT_CURRENT: validation-report .*krate-demo validate.*\n$/,
      plant: (project) => {
        fs.rmSync(file(project, 'validation/validation-report.json'));
      } },
    { step: '4, the settings', code: 2,
      err: /^krate-demo export: render-configuration\.json at \/crf: is not a known member\n$/,
      plant: (project) => {
        project.writeSettings({ schemaVersion: 1, crf: 20 });
      } },
    { step: '5, the tools', code: 1, err: /^krate-demo export: ffmpeg not found: .*\n$/,
      plant: (_project, planted) => {
        planted.tools = temp.path;
      } },
    { step: '6, the project under the lock', code: 1,
      err: /^krate-demo export: E_INPUT_NOT_CURRENT: plugin-metadata is modified.*krate-demo validate.*\n$/,
      plant: (_project, planted) => {
        planted.replaceSnapshot = true;
      } },
    { step: '7, the recordings', code: 1, err: /^segment one: screen-recording is modified.*\n$/,
      plant: (project) => project.replaceRecording('one', 'video', 'changed') },
  ];

  it.each(FAULTS.map((fault, at) => ({ ...fault, at })))('step $step, wins over every later one', async ({ at, code, err }) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const planted: Planted = { extra: [], tools: undefined, replaceSnapshot: false };
    for (const fault of FAULTS.slice(at)) await fault.plant(project, planted);
    // Steps 1 to 5 come before the lock, which changes the date of its folder.
    const listing = (): unknown => project.snapshotOfFiles(at < 5 ? 'full' : 'contents');
    let before = listing();

    const outcome = await run(project, {
      extra: planted.extra,
      ...(planted.tools === undefined ? {} : { io: { env: { ...project.toolsEnv, KRATE_DEMO_FFMPEG: planted.tools } } }),
      deps: beforeTheLock(() => {
        if (planted.replaceSnapshot) fs.appendFileSync(file(project, SNAPSHOT), ' ');
        before = listing();
      }),
    });
    expect(outcome).toEqual({ code, out: '', err: expect.stringMatching(err) as unknown, worked: 0 });
    expect(listing()).toEqual(before);
  });

  it('a usage error is that of the command', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    expect((await run(project, { extra: ['more'] })).err.endsWith(`${EXPORT_USAGE}\n`)).toBe(true);
    expect((await run(project, { command: 'preview', extra: ['more'] })).err).toMatch(/^krate-demo preview: /);
  });

  it('settings that are no JSON have no pointer', async () => {
    const project = await buildAssemblyProject(temp.path, { ...ONE, settings: '{ no json' });
    const { code, err } = await run(project);
    expect(code).toBe(2);
    expect(err).toMatch(/^krate-demo export: render-configuration\.json: not UTF-8 JSON: .+\n$/);
  });

  it('a snapshot replaced and recorded between the two loads is refused', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const replace = await prepared(project, [SNAPSHOT, 'project.json'], () =>
      project.editSnapshot((s) => ({ ...s, plugin: { ...s.plugin, vendor: 'Another' } }), { record: true }));
    const { code, err, worked } = await run(project, { deps: beforeTheLock(replace) });
    expect({ code, worked }, err).toEqual({ code: 1, worked: 0 });
    expect(err).toMatch(/^krate-demo export: E_INPUT_NOT_CURRENT: validation-report .*krate-demo validate/);
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });

  it('three faults in three segments are printed at once', async () => {
    const project = await buildAssemblyProject(temp.path);
    await project.writeLogVersion('first', 'log', 2);
    await project.dropFromLog('second', 'latency');
    await project.replaceRecording('third', 'audio', 'deleted');
    const { code, err, worked } = await run(project, { command: 'preview' });
    expect({ code, worked }).toEqual({ code: 1, worked: 0 });
    expect(err.trimEnd().split('\n').map((line) => line.split(':')[0]))
      .toEqual(['segment first', 'segment second', 'segment third']);
  });
});

describe('what the work is given', () => {
  it('the second load, the effective settings, the recordings and the tools', async () => {
    const project = await buildAssemblyProject(temp.path, { ...ONE, settings: { schemaVersion: 1, openingTitleMs: 0 } });
    const replace = await prepared(project, ['demo.json', 'project.json', 'validation/validation-report.json'], () =>
      project.editDemo((demo) => ({ ...demo, title: 'Edited meanwhile' })));
    const ready = await readyOf(project, beforeTheLock(replace));

    expect(ready.inputs.demo.title).toBe('Edited meanwhile');
    expect(ready.inputs.demoSha256).toBe(sha256Hex(fs.readFileSync(project.paths.demo)));
    const { name, vendor } = project.snapshot.plugin;
    expect(ready.settings).toEqual({ ...DEFAULT_RENDER_SETTINGS, openingTitleMs: 0, closingLines: [name, vendor] });
    expect([...ready.recordings.keys()]).toEqual(['one']);
    expect(ready.tools).toEqual(locateTools(project.toolsEnv, fs.existsSync));
    expect(ready.signal.aborted).toBe(false);
    expect([ready.importer.component, ready.compositor.component]).toEqual(['narration', 'assembly']);
  });

  it('assemblyInputOf takes the project from it', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const ready = await readyOf(project);
    const fit = await ready.importer.fit(ready.inputs);
    const narrationTrack = { path: 'media/narration.wav', sha256: '0'.repeat(64) };
    const input = assemblyInputOf(ready, 'preview', fit, narrationTrack);
    expect(input).toMatchObject({ profile: 'preview', demo: { title: 'Narration test' } });
    expect(input.fit).toBe(fit);
    expect(input.recordings).toBe(ready.recordings);
    expect(input.settings).toBe(ready.settings);
    expect(input.narrationTrack).toBe(narrationTrack);
  });
});

describe('with a preset (specs/krate-demo-phase22/plan.md sections 2.1 and 3.9)', () => {
  const PRESET: PublishingPreset = {
    schemaVersion: 1, id: 'example-site', destination: 'Example site',
    output: { size: { width: 1080, height: 1080 }, frameRate: 30, codec: 'h264' }, aspectRatio: '1:1', audioBitRate: 128_000,
    targetLufs: -16, truePeakDbtp: -2, maxDurationMs: 90_000, source: { urls: ['https://example.com/limits'], readOn: '2026-12-26' },
  };
  const publishWork = (project: AssemblyTestProject): string => file(project, 'publish/.work');

  /** The seam with a folder that holds this one preset. */
  function withPreset(content: object = PRESET): AssemblyCommandDeps {
    const publishingDir = path.join(temp.path, 'publishing');
    fs.mkdirSync(publishingDir, { recursive: true });
    fs.writeFileSync(path.join(publishingDir, 'example-site.json'), JSON.stringify(content));
    return { publishingDir };
  }

  it('the work gets the preset, its settings over those of the project, and the bit rate for the assembly', async () => {
    const configuration = { schemaVersion: 1, openingTitleMs: 0, targetLufs: -20 } as const;
    const project = await buildAssemblyProject(temp.path, { ...ONE, settings: configuration });
    const seen: ReadyProject[] = [];
    const outcome = await run(project, { extra: ['--preset', 'example-site'], deps: withPreset(), work: (r) => {
      seen.push(r);
      return Promise.resolve(0);
    } });
    const [ready] = seen;
    if (ready === undefined) throw new Error(`refused: ${outcome.err}`);
    expect(ready.preset).toEqual(PRESET);
    expect(ready.configuration).toEqual(configuration);
    const { name, vendor } = project.snapshot.plugin;
    expect(ready.settings).toEqual({ ...DEFAULT_RENDER_SETTINGS, openingTitleMs: 0, closingLines: [name, vendor],
      output: PRESET.output, targetLufs: -16, truePeakDbtp: -2 });

    const track = { path: 'media/narration.wav', sha256: '0'.repeat(64) };
    const fit = await ready.importer.fit(ready.inputs);
    expect(assemblyInputOf(ready, 'export', fit, track).publishing).toEqual({ audioBitRate: 128_000 });
    const plain = await readyOf(project);
    expect(plain.preset).toBeUndefined();
    expect(plain.configuration).toEqual(configuration);
    expect(plain.settings.targetLufs).toBe(-20);
    expect(assemblyInputOf(plain, 'export', fit, track)).not.toHaveProperty('publishing');
  });

  it('an unknown or a broken preset wins over the lock, and the arguments win over both', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writeLock(project, process.pid);
    const before = project.snapshotOfFiles('full');
    const deps = withPreset({ ...PRESET, id: 'another' });
    const problem = 'publishing/example-site.json at /id: must be "example-site", the name of the file';
    expect(await run(project, { extra: ['--preset', 'nothing'], deps })).toEqual({ code: 2, out: '', worked: 0,
      err: `krate-demo export: unknown preset 'nothing', the presets are:\nexample-site: ${problem}\n` });
    expect(await run(project, { extra: ['--preset', 'example-site'], deps })).toEqual({ code: 1, out: '', worked: 0,
      err: `krate-demo export: ${problem}\n` });
    const usage = await run(project, { extra: ['more', '--preset', 'nothing'], deps });
    expect(usage).toMatchObject({ code: 2, worked: 0 });
    expect(usage.err).toContain('unexpected argument \'more\'');
    expect(project.snapshotOfFiles('full')).toEqual(before);
  });

  it('publish/.work is there only while the work runs; without a preset it is left alone', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const plant = (): void => {
      fs.mkdirSync(publishWork(project), { recursive: true });
      fs.writeFileSync(path.join(publishWork(project), 'video.mp4'), 'left behind');
    };
    plant();
    expect(await run(project)).toMatchObject({ code: 0, worked: 1 });
    expect(fs.readdirSync(publishWork(project))).toEqual(['video.mp4']);

    let leftBehind: boolean | undefined;
    const outcome = await run(project, { extra: ['--preset', 'example-site'], deps: withPreset(), work: () => {
      leftBehind = fs.existsSync(publishWork(project));
      plant();
      return Promise.reject(new Error('a defect'));
    } });
    expect(outcome).toMatchObject({ code: 1, worked: 1 });
    expect(leftBehind).toBe(false);
    expect(fs.existsSync(publishWork(project))).toBe(false);
  });
});

describe('the lock and the work folder', () => {
  it.each([['returns', 0], ['throws', 1], ['is stopped', 5]] as const)(
    'are there only while the work runs: it %s', async (how, code) => {
      const project = await buildAssemblyProject(temp.path, ONE);
      const before = project.snapshotOfFiles('contents');
      plantWorkFolder(project);
      const signals = testSignals();
      let lock: unknown;
      let leftBehind: boolean | undefined;
      const outcome = await run(project, {
        io: { signals },
        work: () => {
          lock = JSON.parse(fs.readFileSync(lockFile(project), 'utf8'));
          leftBehind = fs.existsSync(workFolder(project));
          plantWorkFolder(project);
          if (how === 'returns') return Promise.resolve(0);
          if (how === 'throws') return Promise.reject(new Error('a defect'));
          signals.raise('SIGINT');
          return Promise.reject(new AssemblyError('stopped', 'the render was stopped'));
        },
      });
      expect(outcome).toMatchObject({ code, worked: 1 });
      expect(lock).toMatchObject({ pid: process.pid, commandLine: ['krate-demo', 'export', project.dir] });
      expect(leftBehind).toBe(false);
      expect(project.snapshotOfFiles('contents')).toEqual(before);
    });

  it('a work folder that cannot be removed at the end keeps the exit code, and the lock is gone', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    let worked = false;
    const { code, err } = await run(project, {
      deps: { fs: { ...nodeRenderFs, rm: (p) => (worked
        ? Promise.reject(Object.assign(new Error('EBUSY: injected'), { code: 'EBUSY' })) : nodeRenderFs.rm(p)) } },
      work: () => {
        worked = true;
        return Promise.resolve(0);
      },
    });
    expect(code).toBe(0);
    expect(err).toMatch(/^krate-demo export: warning: render\/\.work .*EBUSY: injected\n$/);
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });

  it('the lock of another command is never removed', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const lockByAnother = (): void => {
      writeLock(project, process.pid);
    };
    const taken = await run(project, { deps: beforeTheLock(lockByAnother) });
    expect(taken).toMatchObject({ code: 6, worked: 0 });
    expect(taken.err).toMatch(/^krate-demo export: precondition_failed: lock_held: /);
    expect(fs.readFileSync(lockFile(project), 'utf8')).toContain(TEST_RUN_ID);

    fs.rmSync(lockFile(project));
    const replaced = await run(project, {
      work: () => {
        lockByAnother();
        return Promise.resolve(0);
      },
    });
    expect(replaced).toMatchObject({ code: 0, worked: 1 });
    expect(fs.readFileSync(lockFile(project), 'utf8')).toContain(TEST_RUN_ID);
  });

  it('an unreadable lock is a held one', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    fs.writeFileSync(lockFile(project), 'not JSON');
    const { code, err, worked } = await run(project);
    expect({ code, worked }).toEqual({ code: 6, worked: 0 });
    expect(err).toContain('cannot be read');
    expect(fs.readFileSync(lockFile(project), 'utf8')).toBe('not JSON');
  });

  it('a stale lock is recovered with its warning', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writeLock(project, DEAD_PID);
    const { code, err, worked } = await run(project);
    expect({ code, worked }).toEqual({ code: 0, worked: 1 });
    expect(err).toMatch(/^krate-demo export: warning: recovered_lock_without_record: .*\n$/);
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });
});

describe('stopping', () => {
  it.each(['SIGINT', 'SIGBREAK'] as const)('%s aborts the signal of the work', async (name) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const signals = testSignals();
    const seen: unknown[] = [];
    const { code, err } = await run(project, {
      io: { signals },
      work: (ready) => {
        seen.push(signals.count(), ready.signal.aborted);
        signals.raise(name);
        seen.push(ready.signal.aborted);
        return Promise.reject(new AssemblyError('stopped', 'the render was stopped'));
      },
    });
    expect(seen).toEqual([2, false, true]);
    expect({ code, err }).toEqual({ code: 5, err: 'krate-demo export: stopped: the render was stopped\n' });
    expect(signals.count()).toBe(0);
  });

  it('a stop before the work does not start it', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writeLock(project, DEAD_PID);
    const signals = testSignals();
    let err = '';
    const { code, worked } = await run(project, {
      io: {
        signals,
        stderr: (text) => {
          err += text;
          signals.raise('SIGINT'); // the first text is the warning about the stale lock
        },
      },
    });
    expect({ code, worked }).toEqual({ code: 5, worked: 0 });
    expect(err).toMatch(/\nkrate-demo export: stopped: .+\n$/);
    expect(signals.count()).toBe(0);
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });
});

describe('the exit code and the line of an error (plan section 3.12)', () => {
  const noSpace = "ENOSPC: no space left on device, mkdir 'render'";
  const assembly = (code: AssemblyError['code'], exit: ExitCode): readonly [string, Error, ExitCode, string] =>
    [code, new AssemblyError(code, 'the reason'), exit, `${code}: the reason`];

  it.each<readonly [string, Error, ExitCode, string]>([
    assembly('input_changed', 1),
    assembly('assembly_version', 1),
    assembly('assembly_invalid', 1),
    assembly('write_failed', 4),
    assembly('tool_failed', 4),
    assembly('peak_over_limit', 4),
    assembly('check_failed', 4),
    assembly('stalled', 4),
    assembly('stopped', 5),
    ['the track is not written', new NarrationError('track_write_failed', 'media/narration.wav could not be written: EIO'), 4,
      'write_failed: media/narration.wav could not be written: EIO'],
    ['a file is not written', new ProjectError('E_WRITE_FAILED', 'subtitles.srt could not be written: EIO'), 4,
      'write_failed: subtitles.srt could not be written: EIO'],
    ['a system error', Object.assign(new Error(noSpace), { code: 'ENOSPC' }), 4, `write_failed: ${noSpace}`],
    ['another ProjectError', new ProjectError('E_INPUT_NOT_CURRENT', 'cannot record it'), 1,
      'E_INPUT_NOT_CURRENT: cannot record it'],
    ['another NarrationError', new NarrationError('not_recorded', 'no current recording of: one'), 1,
      'no current recording of: one'],
    ['a MetadataError', new MetadataError('snapshot_invalid', 'the snapshot'), 1, 'snapshot_invalid: the snapshot'],
    ['an EngineError', new EngineError('invariant', 'the log'), 1, 'the log'],
  ])('%s', async (_name, error, code, text) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    expect(await run(project, { command: 'preview', work: () => Promise.reject(error) }))
      .toEqual({ code, out: '', err: `krate-demo preview: ${text}\n`, worked: 1 });
    expect(fs.existsSync(lockFile(project))).toBe(false);
  });

  it('a lock that cannot be written', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const { code, err, worked } = await run(project, {
      deps: beforeTheLock(() => {
        // A file in the place of the folder: there is no lock in it, and none can be made.
        fs.rmSync(file(project, 'execution'), { recursive: true });
        fs.writeFileSync(file(project, 'execution'), '');
      }),
    });
    expect({ code, worked }, err).toEqual({ code: 4, worked: 0 });
    expect(err).toMatch(/^krate-demo export: write_failed: E[A-Z]+: .*execution.*\n$/);
  });
});

describe('recordingProblems', () => {
  async function problemsOf(project: AssemblyTestProject): Promise<ReturnType<typeof recordingProblems>> {
    const { pm, demo } = await project.open();
    return recordingProblems(project.dir, demo, await pm.status());
  }

  /** The whole line: the segment, its problems, then the one command that repairs them all (Phase 16 FR-007). */
  function lineOf(project: AssemblyTestProject, id: string, problems: RegExp): unknown {
    const run = `; run krate-demo run "${project.dir}" --host <exe> --segment ${id}`;
    const literal = run.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
    return expect.stringMatching(new RegExp(`^segment ${id}: ${problems.source}${literal}$`));
  }

  it('one line for each segment with a problem, and the recordings of the others', async () => {
    const ids = ['newer_log', 'newer_capture', 'broken', 'no_content', 'no_latency', 'video', 'audio', 'gone',
      'unrecorded', 'newer_changed', 'both', 'good'];
    const project = await buildAssemblyProject(temp.path, { segments: ids.map((id) =>
      ({ id, contentMs: 1000, voice: { durationMs: 900 }, ...(id === 'unrecorded' ? { recording: false } : {}) })) });
    const log = (id: string): string => file(project, `execution/segments/${id}/execution-log.json`);
    await project.writeLogVersion('newer_log', 'log', 2);
    await project.writeLogVersion('newer_capture', 'capture', 2);
    fs.writeFileSync(log('broken'), '{\n  nonsense\n}\n');
    await project.dropFromLog('no_content', 'content');
    await project.dropFromLog('no_latency', 'latency');
    await project.replaceRecording('video', 'video', 'changed');
    await project.replaceRecording('audio', 'audio', 'deleted');
    fs.rmSync(log('gone'));
    await project.writeLogVersion('newer_changed', 'log', 3, { record: false });
    await project.replaceRecording('both', 'video', 'changed');
    await project.replaceRecording('both', 'audio', 'deleted');

    const { lines, recordings } = await problemsOf(project);
    const expected: readonly (readonly [string, RegExp])[] = [
      ['newer_log', /execution-log\.json: schemaVersion 2, this build reads 1/],
      ['newer_capture', /the capture record in execution-log\.json: schemaVersion 2, this build reads 1/],
      ['broken', /execution-log\.json is not JSON: .+/],
      ['no_content', /.* no content range/],
      ['no_latency', /.* no latency/],
      ['video', /screen-recording is modified/],
      ['audio', /plugin-audio is missing/],
      ['gone', /execution-log is missing/],
      ['unrecorded', /execution-log is not-recorded; screen-recording is not-recorded; plugin-audio is not-recorded/],
      ['newer_changed', /execution-log\.json: schemaVersion 3, this build reads 1/],
      ['both', /screen-recording is modified; plugin-audio is missing/],
    ];
    expect(lines).toEqual(expected.map(([id, problems]) => lineOf(project, id, problems)));
    expect([...recordings.keys()]).toEqual(['good']);
  });

  it('a readable log that is not current is named by its state, with the reason if there is one', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }, { id: 'two' }] });
    fs.appendFileSync(file(project, 'execution/segments/one/execution-log.json'), '\n');
    await project.editDemo((demo) => ({
      ...demo, targetDurationMs: 10_001,
      segments: demo.segments.map((s) => (s.id === 'two' ? { ...s, actions: [{ type: 'wait', durationMs: 5001 }] } : s)),
    }));
    const { lines } = await problemsOf(project);
    expect(lines).toEqual([
      lineOf(project, 'one', /execution-log is modified/),
      lineOf(project, 'two', /execution-log is stale \(.+\); screen-recording is stale \(.+\); plugin-audio is stale \(.+\)/),
    ]);
  });

  it('a recording holds the facts of its capture record', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one', contentMs: 2000, recording: {
      videoSize: { width: 1440, height: 900 }, frameRate: 30, sampleRate: 44_100, channels: 1, startSample: 66_150,
      preRollOffsetMs: -112.85 } }] });
    const named = (relative: string): object =>
      ({ path: relative, sha256: sha256Hex(fs.readFileSync(file(project, relative))) });
    const { lines, recordings } = await problemsOf(project);
    expect(lines).toEqual([]);
    expect(recordings.get('one')).toEqual({
      video: named('media/segments/one/screen-recording.mkv'), audio: named('media/segments/one/plugin-audio.wav'),
      videoSize: { width: 1440, height: 900 }, frameRate: 30, sampleRate: 44_100, channels: 1,
      content: { startSample: 66_150, endSample: 66_150 + 88_200 }, preRollOffsetMs: -112.85,
    });
  });
});

describe('removedSegmentLines', () => {
  it('names each removed segment that is still recorded, and the run that forgets it', async () => {
    const project = await buildAssemblyProject(temp.path);
    const linesOf = async (): Promise<readonly string[]> => {
      const { pm, demo } = await project.open();
      return removedSegmentLines(demo, await pm.status(), project.dir);
    };
    expect(await linesOf()).toEqual([]);
    await project.editDemo((demo) => ({ ...demo, segments: demo.segments.slice(0, 1), narration: demo.narration.slice(0, 1),
      targetDurationMs: 2016 }));
    const rest = 'removed from demo.json but still recorded; ' +
      `run krate-demo run "${project.dir}" --host <exe> --segment first`;
    expect(await linesOf()).toEqual([`segment second: ${rest}`, `segment third: ${rest}`]);
    // `export` alone refuses for it, so the shared part does not.
    expect(await run(project)).toMatchObject({ code: 0, worked: 1 });
  });
});

const RESULT: RenderResult = {
  durationMs: 14_247, frames: 855, loudnessLufs: -14.04, truePeakDbtp: -1.26,
  gainsDb: { voice: 3.21, plugin: -2, mix: -0.01 }, limiterDbtp: -1.5, encodes: 1, ffmpegVersion: 'ffmpeg version 9.1-test',
  warnings: ['the first', 'the second'],
};

describe('renderWithProgress', () => {
  it('prints a line only when the percentage grew by 5 or more', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const jobs: RenderJob[] = [];
    const ready = await readyOf(project, { createCompositor: () => ({
      ...createVideoCompositor(),
      render: (job) => {
        jobs.push(job);
        for (const done of [0, 1, 49, 50, 51, 99, 100, 149, 700, 740, 749, 750, 1000, 1000]) job.onProgress(done, 1000);
        return Promise.resolve(RESULT);
      },
    }) });
    const io = project.io();
    const paths = { assemblyPath: 'render/assembly.json', outputPath: 'render/final-demo.mp4' };
    expect(await renderWithProgress(ready, paths, io)).toBe(RESULT);
    expect(io.out()).toBe([5, 10, 70, 75, 100].map((n) => `rendering ${String(n)} %\n`).join(''));
    expect(io.err()).toBe('');
    expect(jobs).toHaveLength(1);
    expect(jobs[0]).toMatchObject({ ...paths, projectDir: project.dir, tools: ready.tools });
    expect(jobs[0]?.signal).toBe(ready.signal);
    expect(jobs[0]?.env).toBe(io.env);
  });
});

describe('resultLines', () => {
  it('holds every item of FR-009, then the warnings', () => {
    expect(resultLines('render/final-demo.mp4', RESULT)).toEqual([
      'video: render/final-demo.mp4',
      'duration: 14.2 s',
      'loudness: -14.0 LUFS',
      'true peak: -1.3 dBTP',
      'gains: voice +3.2 dB, plugin -2.0 dB, mix 0.0 dB',
      'FFmpeg: ffmpeg version 9.1-test',
      'warning: the first',
      'warning: the second',
    ]);
  });

  it('says silent for what has no level', () => {
    const lines = resultLines('render/preview.mp4', { ...RESULT, loudnessLufs: null, truePeakDbtp: null,
      gainsDb: { voice: null, plugin: null, mix: null }, warnings: [] });
    expect(lines.slice(2)).toEqual(['loudness: silent', 'true peak: silent', 'gains: voice silent, plugin silent, mix silent',
      'FFmpeg: ffmpeg version 9.1-test']);
  });
});
