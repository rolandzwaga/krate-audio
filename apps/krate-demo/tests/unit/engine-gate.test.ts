// The gate at the run level (specs/krate-demo-phase10/spec.md FR-002 to FR-008, SC-006, SC-008, SC-022, SC-023; plan
// sections 3.1 "Rules", 3.4 steps 3, 8, 10 and 11, 3.11 "The fs seam", 7.2 rows SC-006, SC-008, SC-022, SC-023, FR-003,
// FR-007; tasks.md T050 and correction 6). Every case drives `createExecutionEngine(deps).run(request)` on the fake
// engine host and the scripted capture, vitest fake timers, a project from `buildEngineProject` under a temp directory.
// A change to an input is written to the real file on disk by a hook at the moment the case names, never keyed on a
// call count.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { validateCommand } from '../../src/cli/validate.ts';
import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo } from '../../src/engine/compile.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import type { EngineDeps, RunRequest, RunResult } from '../../src/engine/index.ts';
import { EngineError } from '../../src/engine/errors.ts';
import type { RunEvent } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import { openProject } from '../../src/project/index.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidatedDemo, ValidationContext } from '../../src/validator/gate.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions } from '../helpers/fake-engine-host.ts';
import { listTree } from '../helpers/listing.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { CaptureScript, ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

// FR-007's counter: `node:fs` and `node:fs/promises` delegate to the real modules and count the reads of one resolved
// path (plan section 3.11). The project manager's own reads (src/project/: the demo-file record and status hash it) are
// not the engine's and are left out by their stack.
const reads = vi.hoisted(() => ({ target: null as string | null, count: 0 }));
vi.mock('node:fs', async (importOriginal) => {
  const real = await importOriginal<typeof import('node:fs')>();
  const nodePath = await import('node:path');
  const note = (p: unknown): void => {
    if (reads.target === null || typeof p !== 'string' || nodePath.resolve(p) !== reads.target) return;
    if (/[\\/]src[\\/]project[\\/]/.test(new Error().stack ?? '')) return;
    reads.count += 1;
  };
  const readFileSync = ((p: unknown, ...rest: unknown[]) => {
    note(p);
    return (real.readFileSync as (...a: unknown[]) => unknown)(p, ...rest);
  }) as typeof real.readFileSync;
  return { ...real, readFileSync, default: { ...real, readFileSync } };
});
vi.mock('node:fs/promises', async (importOriginal) => {
  const real = await importOriginal<typeof import('node:fs/promises')>();
  const nodePath = await import('node:path');
  const readFile = ((p: unknown, ...rest: unknown[]) => {
    if (reads.target !== null && typeof p === 'string' && nodePath.resolve(p) === reads.target
      && !/[\\/]src[\\/]project[\\/]/.test(new Error().stack ?? '')) reads.count += 1;
    return (real.readFile as (...a: unknown[]) => unknown)(p, ...rest);
  }) as typeof real.readFile;
  return { ...real, readFile, default: { ...real, readFile } };
});

// The project manager behind `openProject`, wrapped so a case can make `record` refuse for one kind, or act right after
// one kind is recorded (correction 6).
const pmSeam = vi.hoisted(() => ({
  refuse: null as { kind: string; code: string } | null,
  afterRecord: null as { kind: string; run: () => Promise<void> } | null,
}));
vi.mock('../../src/project/project-manager.ts', async (importOriginal) => {
  const real = await importOriginal<typeof import('../../src/project/project-manager.ts')>();
  const { ProjectError } = await import('../../src/project/errors.ts');
  const wrap = <T extends { record: (req: never) => Promise<unknown> }>(pm: T): T => ({
    ...pm,
    record: async (req: { kind: string }) => {
      const refuse = pmSeam.refuse;
      if (refuse !== null && refuse.kind === req.kind) {
        throw new ProjectError(refuse.code as 'E_WRITE_FAILED', `scripted ${refuse.code}`, req.kind);
      }
      const entry = await pm.record(req as never);
      const after = pmSeam.afterRecord;
      if (after !== null && after.kind === req.kind) {
        pmSeam.afterRecord = null;
        await after.run();
      }
      return entry;
    },
  });
  return {
    ...real,
    openProject: async (...args: Parameters<typeof real.openProject>) => wrap(await real.openProject(...args)),
    createProject: async (...args: Parameters<typeof real.createProject>) => wrap(await real.createProject(...args)),
  };
});

const temp = useTempDir('krate-demo-p10-gate-');
useEngineHarness();

// ---- The rig -----------------------------------------------------------------------------------------------------------

interface DemoDoc {
  readonly targetDurationMs: number;
  readonly segments: readonly { readonly id: string; readonly startTimeMs: number }[];
  readonly narration: readonly { readonly demoSegmentId: string }[];
  readonly shots: readonly { readonly segmentId: string }[];
}
const PROFUNDUM = JSON.parse(fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json'), 'utf8')) as DemoDoc;
const SEGMENT_MS: Readonly<Record<string, number>> = { the_mass: 5500, bass_morph: 5000, glide_line: 4000 };

/** The Profundum fixture with only the named segments, laid end to end, still valid. */
function demoWith(ids: readonly string[]): DemoDoc {
  let at = 0;
  const segments = ids.map((id) => {
    const s = PROFUNDUM.segments.find((x) => x.id === id);
    const ms = SEGMENT_MS[id];
    if (s === undefined || ms === undefined) throw new Error(`no segment ${id}`);
    const placed = { ...s, startTimeMs: at };
    at += ms;
    return placed;
  });
  return { ...PROFUNDUM, targetDurationMs: at, segments,
    narration: PROFUNDUM.narration.filter((n) => ids.includes(n.demoSegmentId)),
    shots: PROFUNDUM.shots.filter((s) => ids.includes(s.segmentId)) };
}
const TWO = demoWith(['the_mass', 'bass_morph']);

const RUN_CONFIGURATION = { schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
  capture: { videoSize: { width: 1280, height: 720 } }, retries: 1, audibleWindowMs: 250 };

interface ValidateCall {
  readonly context: ValidationContext;
  readonly result: ReturnType<typeof validateDemo>;
}

interface Rig {
  readonly project: EngineProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  readonly events: RunEvent[];
  readonly validates: ValidateCall[];
  readonly compiles: ValidatedDemo[];
  readonly engine: ReturnType<typeof createExecutionEngine>;
}

type CompileSeam = (real: EngineDeps['compile'], validated: ValidatedDemo,
  options: Parameters<EngineDeps['compile']>[1]) => Promise<CompiledDemo>;

interface RigOptions {
  readonly host?: FakeEngineHostOptions;
  readonly capture?: CaptureScript;
  /** Runs after each `validate` call with its context (stage 2 has `pluginFacts`). */
  readonly afterValidate?: (context: ValidationContext) => void;
  /** Replaces the compile seam; `real` is the delegating spy. */
  readonly compile?: CompileSeam;
  readonly afterCompile?: () => void | Promise<void>;
  /** Sees every host session the engine opens. */
  readonly onOpen?: (host: HostAdapter) => void;
}

const hosts: FakeEngineHost[] = [];

beforeEach(() => {
  reads.target = null;
  reads.count = 0;
  pmSeam.refuse = null;
  pmSeam.afterRecord = null;
});

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

function buildProject(demo: unknown = TWO, runConfiguration: unknown = RUN_CONFIGURATION): Promise<EngineProject> {
  return buildEngineProject(temp.path, { demo, runConfiguration });
}

function rigOn(project: EngineProject, o: RigOptions = {}): Rig {
  const host = fakeEngineHost({ clock: systemClock, ...o.host });
  hosts.push(host);
  const capture = scriptedCapture(o.capture ?? {}, { clock: systemClock });
  const validates: ValidateCall[] = [];
  const compiles: ValidatedDemo[] = [];
  const realCompile: EngineDeps['compile'] = async (validated, options) => {
    compiles.push(validated);
    return compile(validated, options);
  };
  const deps: Partial<EngineDeps> = {
    openHost: async (options) => {
      const adapter = await host.openHost(options);
      o.onOpen?.(adapter);
      return adapter;
    },
    createCapture: () => capture,
    clock: systemClock,
    validate: (bytes, context) => {
      const result = validateDemo(bytes, context);
      validates.push({ context, result });
      o.afterValidate?.(context);
      return result;
    },
    compile: async (validated, options) => {
      const result = o.compile === undefined ? await realCompile(validated, options)
        : await o.compile(realCompile, validated, options);
      await o.afterCompile?.();
      return result;
    },
  };
  const engine = createExecutionEngine(deps);
  const events: RunEvent[] = [];
  engine.onEvent((e) => {
    events.push(e);
  });
  return { project, host, capture, events, validates, compiles, engine };
}

function requestOf(project: EngineProject, o: Partial<RunRequest> = {}): RunRequest {
  return { projectDir: project.dir, hostExe: project.hostExe, mode: 'full', dryRun: false, env: project.env,
    commandLine: ['krate-demo', 'run', project.dir], ...o };
}

function runOn(rig: Rig, o: Partial<RunRequest> = {}, each?: () => void | Promise<void>): Promise<RunResult> {
  return driveEngine(rig.engine.run(requestOf(rig.project, o)), each);
}

function ran(result: RunResult): Extract<RunResult, { kind: 'ran' }> {
  if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result).slice(0, 2000)}`);
  return result;
}

function sha256(bytes: Uint8Array | string): string {
  return createHash('sha256').update(bytes).digest('hex');
}

function sent(rig: Rig): string[] {
  return rig.host.sessions.flatMap((s) => s.received.map((m) => m.method));
}

function starts(rig: Rig): number {
  return rig.capture.calls.filter((c) => c.method === 'start').length;
}

function lockPath(project: EngineProject): string {
  return path.join(project.dir, 'execution', 'run.lock');
}

/** Valid JSON, new bytes: the file's hash changes, its meaning does not. */
function touchDemo(project: EngineProject): void {
  fs.appendFileSync(project.paths.demo, '\n');
}

function expectPrecondition(rig: Rig, result: RunResult, reason: string): Extract<RunResult, { kind: 'ran' }> {
  const r = ran(result);
  expect(r.exitCode).toBe(6);
  expect(r.record.state).toBe('failed');
  expect(r.record.category).toBe('precondition_failed');
  expect(r.record.reason).toBe(reason);
  expect(fs.existsSync(lockPath(rig.project))).toBe(false);
  return r;
}

// ---- SC-006 -----------------------------------------------------------------------------------------------------------

describe('SC-006: the gate holds the bytes', () => {
  it('invalid file', async () => {
    const project = await buildProject();
    fs.writeFileSync(project.paths.demo, '{"schemaVersion": 1}\n');
    const before = listTree(temp.path);
    const rig = rigOn(project);
    const result = await runOn(rig);
    if (result.kind !== 'stage1_failed') throw new Error(`expected stage1_failed, got ${result.kind}`);
    expect(result.exitCode).toBe(1);
    expect(result.report.demoFile.sha256).toBe(sha256(fs.readFileSync(project.paths.demo)));
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(listTree(temp.path)).toEqual(before);
  });

  it('changed before first take', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { afterCompile: () => {
      touchDemo(project);
    } });
    const result = expectPrecondition(rig, await runOn(rig), 'demo_file_changed');
    expect(starts(rig)).toBe(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
    expect(sent(rig)).toContain('host.shutdown');
  });

  it('changed between segments', async () => {
    const project = await buildProject();
    // Segment 1's segment_ended (after its promotion): the capture's finish would land before the promotion.
    const rig = rigOn(project);
    rig.engine.onEvent((e) => {
      if (e.type === 'segment_ended' && e.segmentId === 'the_mass') touchDemo(project);
    });
    const result = expectPrecondition(rig, await runOn(rig), 'demo_file_changed');
    expect(starts(rig)).toBe(1);
    expect(result.record.segments.map((s) => [s.id, s.outcome])).toEqual([['the_mass', 'completed'],
      ['bass_morph', 'not_run']]);
  });

  it('changed between stage 2 and compile', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { afterValidate: (context) => {
      if (context.pluginFacts !== undefined) touchDemo(project);
    } });
    const result = expectPrecondition(rig, await runOn(rig), 'demo_file_changed');
    expect(sent(rig)).toContain('host.shutdown');
    expect(sent(rig)).not.toContain('editor.open');
    expect(starts(rig)).toBe(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });

  it('dry run: changed between stage 1 and compile', async () => {
    const project = await buildProject();
    let before: ReturnType<typeof listTree> = [];
    const rig = rigOn(project, { afterValidate: () => {
      touchDemo(project);
      before = listTree(temp.path);
    } });
    const result = await runOn(rig, { dryRun: true });
    expect(result).toMatchObject({ kind: 'dry_run_refused', exitCode: 6, reason: 'demo_file_changed' });
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(listTree(temp.path)).toEqual(before);
  });

  it('changed before a retry', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { capture: { attempts: [{ fail: { at: 'finish', category: 'frames_dropped' },
      onFinish: () => {
        touchDemo(project);
      } }] } });
    const result = expectPrecondition(rig, await runOn(rig), 'demo_file_changed');
    expect(starts(rig)).toBe(1);
    expect(fs.readdirSync(path.join(project.dir, 'execution', 'segments', 'the_mass', 'attempts'))).toHaveLength(1);
    expect(rig.events.filter((e) => e.type === 'retry_scheduled')).toHaveLength(0);
    const first = result.record.segments[0];
    expect(first?.outcome).toBe('not_run');
    expect(first?.attempts.map((a) => a.outcome)).toEqual(['failed']);
    expect(result.record.segments[1]?.outcome).toBe('not_run');
  });

  it('changed during a pause, then continue', async () => {
    const project = await buildProject();
    const rig = rigOn(project);
    let phase: 'run' | 'pausing' | 'continued' = 'run';
    let startsAtContinue = -1;
    const result = await runOn(rig, {}, () => {
      if (phase === 'run' && rig.capture.status().state === 'recording') {
        rig.engine.pause();
        phase = 'pausing';
      } else if (phase === 'pausing' && rig.events.some((e) => e.type === 'paused')) {
        touchDemo(project);
        startsAtContinue = starts(rig);
        rig.engine.continue();
        phase = 'continued';
      }
    });
    const r = expectPrecondition(rig, result, 'demo_file_changed');
    expect(phase).toBe('continued');
    expect(starts(rig)).toBe(startsAtContinue);
    expect(r.record.segments[0]?.outcome).toBe('not_run');
  });

  it('edited after validate, invalid', async () => {
    const project = await buildProject();
    expect(await validateCommand([project.dir], { cwd: project.dir, env: project.env, stdout: () => undefined,
      stderr: () => undefined })).toBe(0);
    fs.writeFileSync(project.paths.demo, '{"schemaVersion": 1}\n');
    const before = listTree(temp.path);
    const rig = rigOn(project);
    const result = await runOn(rig);
    if (result.kind !== 'stage1_failed') throw new Error(`expected stage1_failed, got ${result.kind}`);
    expect(result.report.demoFile.sha256).toBe(sha256(fs.readFileSync(project.paths.demo)));
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(listTree(temp.path)).toEqual(before);
  });

  it('edited after validate, still valid', async () => {
    const project = await buildProject();
    expect(await validateCommand([project.dir], { cwd: project.dir, env: project.env, stdout: () => undefined,
      stderr: () => undefined })).toBe(0);
    fs.writeFileSync(project.paths.demo, `${JSON.stringify({ ...TWO, title: 'Edited after validate' }, null, 2)}\n`);
    const newSha = sha256(fs.readFileSync(project.paths.demo));
    const rig = rigOn(project);
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(0);
    expect(result.stage2Report?.demoFile.sha256).toBe(newSha);
    expect(result.record.demoSha256).toBe(newSha);

    // The manifest: demo-file, then the validation report, then the replay entries (recordedAt order); the capture:
    // preflight, then one start and finish per segment.
    const pm = await openProject(project.dir, { env: project.env });
    const at = (kind: string, key?: string): string => {
      const e = pm.entries().find((x) => x.kind === kind && x.key === key);
      if (e === undefined) throw new Error(`no ${kind} ${key ?? ''}`);
      return e.recordedAt;
    };
    expect(pm.entries().find((e) => e.kind === 'demo-file')?.sha256).toBe(newSha);
    expect(at('demo-file') <= at('validation-report')).toBe(true);
    for (const key of ['the_mass', 'bass_morph']) {
      for (const kind of ['execution-log', 'plugin-audio', 'screen-recording']) {
        expect(at('validation-report') <= at(kind, key)).toBe(true);
      }
    }
    expect(rig.capture.calls.map((c) => c.method)).toEqual(['preflight', 'start', 'finish', 'start', 'finish']);
  });
});

// ---- SC-008, SC-022 ---------------------------------------------------------------------------------------------------

describe('stage 2 (SC-008, SC-022)', () => {
  it('stage 2 refuses on buses', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { host: { buses: { audioInputs: [], audioOutputs: [{ name: 'Output', channels: 2 }],
      eventInputs: 0 } } });
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(1);
    expect(result.record.category).toBe('validation_failed');
    expect(result.stage2Report?.valid).toBe(false);
    expect(result.stage2Report?.findings.map((f) => f.ruleId)).toContain('plugin_has_no_event_input');
    expect(sent(rig)).toContain('host.shutdown');
    expect(sent(rig)).not.toContain('process.start');
    expect(sent(rig)).not.toContain('editor.open');
    // The recorder's preflight is a precondition before any host (FR-003); nothing else reaches the capture.
    expect(rig.capture.calls.map((c) => c.method)).toEqual(['preflight']);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });

  it('tailSamples reaches pluginInfo and stage 2', async () => {
    const project = await buildProject();
    const infos: string[] = [];
    const rig = rigOn(project, { host: { tailSamples: '24000' }, onOpen: (host) => {
      infos.push(host.pluginInfo().tailSamples);
    } });
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(0);
    expect(infos).toEqual(['24000']);
    const stage2 = rig.validates.find((v) => v.context.pluginFacts !== undefined);
    expect(stage2?.context.pluginFacts?.tailSamples).toBe('24000');
  });
});

// ---- SC-023 -----------------------------------------------------------------------------------------------------------

describe('SC-023: only the stage-2 object is compiled', () => {
  it('compile gets the stage-2 object', async () => {
    const rig = rigOn(await buildProject());
    expect(ran(await runOn(rig)).exitCode).toBe(0);
    const stage2 = rig.validates.find((v) => v.context.pluginFacts !== undefined);
    expect(stage2?.result.validated).toBeDefined();
    expect(rig.compiles).toHaveLength(1);
    expect(rig.compiles[0]).toBe(stage2?.result.validated);
  });

  it('dry run compiles the stage-1 object once', async () => {
    const rig = rigOn(await buildProject());
    expect((await runOn(rig, { dryRun: true })).kind).toBe('dry_run');
    expect(rig.validates).toHaveLength(1);
    expect(rig.compiles).toHaveLength(1);
    expect(rig.compiles[0]).toBe(rig.validates[0]?.result.validated);
  });

  let lastContext: ValidationContext | undefined;
  const handBuilt: CompileSeam = async (real, validated, options) => ({ ...(await real(validated, options)) });
  const another: CompileSeam = async (real, validated, options) => {
    // The real result of another ValidatedDemo of the same bytes and context.
    if (lastContext === undefined) throw new Error('no validate call yet');
    const other = validateDemo(fs.readFileSync(options.demoFilePath), lastContext);
    if (other.validated === undefined || other.validated === validated) throw new Error('no other ValidatedDemo');
    return real(other.validated, options);
  };

  it.each([['a compile seam returning a hand-built CompiledDemo is refused', handBuilt],
    ['the real result of another ValidatedDemo is refused', another]] as const)('%s', async (_name, seam) => {
    const project = await buildProject();
    const rig = rigOn(project, { compile: seam, afterValidate: (context) => {
      lastContext = context;
    } });
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(4);
    expect(result.record.category).toBe('engine_defect');
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
    expect(sent(rig)).not.toContain('editor.open');
    expect(sent(rig)).not.toContain('schedule.upload');
    expect(starts(rig)).toBe(0);
    expect(fs.existsSync(lockPath(project))).toBe(false);

    // Dry run: no outline, the invariant refusal.
    const dry = rigOn(project, { compile: seam, afterValidate: (context) => {
      lastContext = context;
    } });
    const error: unknown = await dry.engine.run(requestOf(project, { dryRun: true })).then(() => null, (e: unknown) => e);
    expect(error).toBeInstanceOf(EngineError);
    expect((error as EngineError).name_).toBe('invariant');
    expect(dry.host.spawns).toHaveLength(0);
  });
});

// ---- FR-003 -----------------------------------------------------------------------------------------------------------

describe('FR-003: the preconditions', () => {
  it('input not current exits 6', async () => {
    const project = await buildProject();
    // After stage 1 read the inputs, the snapshot's bytes change on disk: plugin-metadata is no longer current.
    const rig = rigOn(project, { afterValidate: (context) => {
      if (context.pluginFacts === undefined) fs.appendFileSync(project.paths.snapshot, '\n');
    } });
    const result = expectPrecondition(rig, await runOn(rig), 'input_not_current');
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });

  it('inputs not current before the run starts: the run record failed, exit 6 (FR-003, FR-048)', async () => {
    const project = await buildProject();
    // plugin-metadata is edited before the run and not re-recorded: it is `modified` when the run starts.
    fs.appendFileSync(project.paths.snapshot, '\n');
    const rig = rigOn(project);
    const result = expectPrecondition(rig, await runOn(rig), 'input_not_current');
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
    const onDisk = JSON.parse(fs.readFileSync(result.recordPath, 'utf8')) as { state: string; reason: string };
    expect([onDisk.state, onDisk.reason]).toEqual(['failed', 'input_not_current']);
  });

  it('recorder unavailable exits 6 before any spawn', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { capture: { preflight: { ok: false, category: 'recorder_unavailable',
      message: 'scripted: no ffmpeg' } } });
    const result = expectPrecondition(rig, await runOn(rig), 'recorder_unavailable');
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls.map((c) => c.method)).toEqual(['preflight']);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });

  it('bundle changed exits 6', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { afterValidate: (context) => {
      if (context.pluginFacts !== undefined) return;
      const file = fs.readdirSync(project.module, { recursive: true, withFileTypes: true }).find((e) => e.isFile());
      if (file === undefined) throw new Error('the stub bundle has no file');
      fs.appendFileSync(path.join(file.parentPath, file.name), 'changed\n');
    } });
    // SC-004's failed-precondition case: 0 host spawns, 0 recorder starts, 0 preflight calls, the record failed, the
    // lock removed (expectPrecondition), exit 6.
    const result = expectPrecondition(rig, await runOn(rig), 'plugin_build_changed');
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });
});

// ---- FR-007 -----------------------------------------------------------------------------------------------------------

describe('FR-007', () => {
  it('demo.json read only by inputs, compile and rehash', async () => {
    const project = await buildProject();
    // Segment 1 fails once retriably (retries 1): three attempts in all.
    const rig = rigOn(project, { capture: { attempts: [{ fail: { at: 'finish', category: 'frames_dropped' } }] } });
    reads.target = path.resolve(project.paths.demo);
    const result = ran(await runOn(rig));
    reads.target = null;
    expect(result.exitCode).toBe(0);
    expect(starts(rig)).toBe(3);
    expect(reads.count).toBe(1 + 1 + 3);

    reads.count = 0;
    reads.target = path.resolve(project.paths.demo);
    const dry = await runOn(rigOn(project), { dryRun: true });
    reads.target = null;
    expect(dry.kind).toBe('dry_run');
    expect(reads.count).toBe(1 + 1);
  });
});

// ---- Correction 6: `recordValidation` refusals --------------------------------------------------------------------------

describe('correction 6: recordValidation refusals', () => {
  it('demo_changed is precondition_failed(demo_file_changed)', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { afterCompile: () => {
      touchDemo(project);
    } });
    const result = expectPrecondition(rig, await runOn(rig), 'demo_file_changed');
    expect(sent(rig)).toContain('host.shutdown');
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });

  it('snapshot_changed is precondition_failed(input_not_current)', async () => {
    const project = await buildProject();
    // Right after the run records demo-file, plugin-metadata is edited and re-recorded (as `krate-demo metadata` would).
    pmSeam.afterRecord = { kind: 'demo-file', run: async () => {
      fs.appendFileSync(project.paths.snapshot, '\n');
      await (await openProject(project.dir, { env: project.env }))
        .record({ kind: 'plugin-metadata', path: 'metadata/plugin-metadata.json' });
    } };
    const rig = rigOn(project);
    const result = expectPrecondition(rig, await runOn(rig), 'input_not_current');
    expect(pmSeam.afterRecord).toBeNull();
    expect(sent(rig)).toContain('host.shutdown');
    expect(starts(rig)).toBe(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });

  it('an input edited and not re-recorded is precondition_failed(input_not_current)', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { afterCompile: () => {
      fs.appendFileSync(project.paths.snapshot, '\n');
    } });
    const result = expectPrecondition(rig, await runOn(rig), 'input_not_current');
    expect(starts(rig)).toBe(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });

  it('build_changed is precondition_failed(plugin_build_changed)', async () => {
    const project = await buildProject();
    const rig = rigOn(project, { afterCompile: () => {
      const build = JSON.parse(fs.readFileSync(project.paths.pluginBuild, 'utf8')) as Record<string, unknown>;
      fs.writeFileSync(project.paths.pluginBuild, `${JSON.stringify({ ...build, bundleSha256: 'b'.repeat(64) }, null, 2)}\n`);
    } });
    const result = expectPrecondition(rig, await runOn(rig), 'plugin_build_changed');
    expect(starts(rig)).toBe(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
  });

  it.each([['provenance_bounds', 'demo-file', 'E_PROVENANCE_BOUNDS'],
    ['a thrown E_WRITE_FAILED', 'validation-report', 'E_WRITE_FAILED']] as const)(
    '%s is artifact_write_failed exit 4', async (_name, kind, code) => {
      const project = await buildProject();
      const rig = rigOn(project, { afterCompile: () => {
        pmSeam.refuse = { kind, code };
      } });
      const result = ran(await runOn(rig));
      pmSeam.refuse = null;
      expect(result.exitCode).toBe(4);
      expect(result.record.state).toBe('failed');
      expect(result.record.category).toBe('artifact_write_failed');
      expect(sent(rig)).toContain('host.shutdown');
      expect(starts(rig)).toBe(0);
      expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
      expect(fs.existsSync(lockPath(project))).toBe(false);
    });
});
