// The run modes at the engine API (specs/krate-demo-phase10/spec.md FR-013 to FR-018, FR-055, FR-070, FR-077, SC-002,
// SC-024, SC-026's resume half; plan sections 3.1, 3.4 steps 1, 4, 5, 12 and 13, 7.2 rows SC-002, SC-024, SC-026;
// tasks.md T050). Every case drives `createExecutionEngine({openHost, createCapture, clock}).run(request)` on the fake
// engine host and the scripted capture, vitest fake timers, a project from `buildEngineProject` under a temp directory.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { createExecutionEngine } from '../../src/engine/index.ts';
import type { DryRunOutline, EngineDeps, ExecutionEngine, RunRequest, RunResult } from '../../src/engine/index.ts';
import { EngineError } from '../../src/engine/errors.ts';
import type { RunEvent } from '../../src/engine/jobs.ts';
import { systemClock } from '../../src/host/clock.ts';
import { openProject } from '../../src/project/index.ts';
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

// The project manager behind every `openProject` / `createProject`, wrapped so a case can watch `forget` and make it
// refuse (SC-024 "the pm.forget seam throws"); everything else delegates to the real manager.
const pmSeam = vi.hoisted(() => ({ forgetFails: false, forgets: [] as { kind: string; key: string | undefined }[] }));
vi.mock('../../src/project/project-manager.ts', async (importOriginal) => {
  const real = await importOriginal<typeof import('../../src/project/project-manager.ts')>();
  const { ProjectError } = await import('../../src/project/errors.ts');
  // The manager is a frozen object of closures (src/project/project-manager.ts managerFor): a copy with `forget` replaced.
  const wrap = <T extends { forget: (ref: never) => Promise<void> }>(pm: T): T => ({
    ...pm,
    forget: async (ref: { kind: string; key?: string }) => {
      pmSeam.forgets.push({ kind: ref.kind, key: ref.key });
      if (pmSeam.forgetFails) throw new ProjectError('E_WRITE_FAILED', 'scripted forget refusal', ref.kind);
      return pm.forget(ref as never);
    },
  });
  return {
    ...real,
    openProject: async (...args: Parameters<typeof real.openProject>) => wrap(await real.openProject(...args)),
    createProject: async (...args: Parameters<typeof real.createProject>) => wrap(await real.createProject(...args)),
  };
});

const temp = useTempDir('krate-demo-p10-modes-');
useEngineHarness();

// ---- The rig (fake host, scripted capture, the engine) ---------------------------------------------------------------

interface DemoDoc {
  readonly targetDurationMs: number;
  readonly segments: readonly { readonly id: string; readonly startTimeMs: number }[];
  readonly narration: readonly { readonly demoSegmentId: string }[];
  readonly shots: readonly { readonly segmentId: string }[];
}
const PROFUNDUM = JSON.parse(fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json'), 'utf8')) as DemoDoc;

/** Each fixture segment's planned duration (the validator's outline of the fixture). */
const SEGMENT_MS: Readonly<Record<string, number>> = { the_mass: 5500, bass_morph: 5000, glide_line: 4000 };

/**
 * The Profundum fixture with only the named segments, in the given order: start times laid end to end, the target the
 * sum, and the narration and shots of the dropped segments removed, so the file stays valid.
 */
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

const RUN_CONFIGURATION = { schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
  capture: { videoSize: { width: 1280, height: 720 } }, retries: 1, audibleWindowMs: 250 };

interface Rig {
  readonly project: EngineProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  readonly engine: ExecutionEngine;
  readonly events: RunEvent[];
}

const hosts: FakeEngineHost[] = [];

beforeEach(() => {
  pmSeam.forgetFails = false;
  pmSeam.forgets.length = 0;
});

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

function buildProject(demo: unknown = PROFUNDUM, runConfiguration: unknown = RUN_CONFIGURATION): Promise<EngineProject> {
  return buildEngineProject(temp.path, { demo, runConfiguration });
}

function rigOn(project: EngineProject, o: { readonly host?: FakeEngineHostOptions; readonly capture?: CaptureScript;
  readonly deps?: Partial<EngineDeps> } = {}): Rig {
  const host = fakeEngineHost({ clock: systemClock, ...o.host });
  hosts.push(host);
  const capture = scriptedCapture(o.capture ?? {}, { clock: systemClock });
  const engine = createExecutionEngine({ openHost: host.openHost, createCapture: () => capture, clock: systemClock,
    ...o.deps });
  const events: RunEvent[] = [];
  engine.onEvent((e) => {
    events.push(e);
  });
  return { project, host, capture, engine, events };
}

function requestOf(project: EngineProject, o: Partial<RunRequest> = {}): RunRequest {
  return { projectDir: project.dir, hostExe: project.hostExe, mode: 'full', dryRun: false, env: project.env,
    commandLine: ['krate-demo', 'run', project.dir], ...o };
}

function runOn(rig: Rig, o: Partial<RunRequest> = {}): Promise<RunResult> {
  return driveEngine(rig.engine.run(requestOf(rig.project, o)));
}

function ran(result: RunResult): Extract<RunResult, { kind: 'ran' }> {
  if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result)}`);
  return result;
}

function startedIds(events: readonly RunEvent[]): string[] {
  return events.flatMap((e) => (e.type === 'segment_started' ? [e.segmentId] : []));
}

function lockPath(project: EngineProject): string {
  return path.join(project.dir, 'execution', 'run.lock');
}

// ---- SC-002 -----------------------------------------------------------------------------------------------------------

describe('SC-002: the modes', () => {
  it('dry run spawns nothing', async () => {
    const project = await buildProject();
    const before = listTree(temp.path);
    const rig = rigOn(project);
    const result = await runOn(rig, { dryRun: true });
    expect(result.kind).toBe('dry_run');
    expect(result.exitCode).toBe(0);
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(fs.existsSync(lockPath(project))).toBe(false);
    expect(listTree(temp.path)).toEqual(before);
    expect(rig.events).toEqual([]);
  });

  it('--segment runs only it', async () => {
    const rig = rigOn(await buildProject(demoWith(['the_mass', 'bass_morph'])));
    const result = ran(await runOn(rig, { mode: 'segments', segmentIds: ['bass_morph'] }));
    expect(result.exitCode).toBe(0);
    expect(startedIds(rig.events)).toEqual(['bass_morph']);
    expect(result.record.segments.map((s) => [s.id, s.outcome])).toEqual([['bass_morph', 'completed']]);
    expect(rig.capture.calls.filter((c) => c.method === 'start')).toHaveLength(1);
  });

  it('full runs all in order', async () => {
    const rig = rigOn(await buildProject());
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(0);
    expect(result.record.state).toBe('completed');
    expect(startedIds(rig.events)).toEqual(['the_mass', 'bass_morph', 'glide_line']);
    expect(result.record.segments.map((s) => [s.id, s.outcome])).toEqual([['the_mass', 'completed'],
      ['bass_morph', 'completed'], ['glide_line', 'completed']]);
  });

  it('resume after action_failed runs segment 2 only', async () => {
    // glide_line's live load_preset completing after settleMs (300 ms) is action_failed (SC-004 "action timeout").
    const project = await buildProject(demoWith(['the_mass', 'glide_line', 'bass_morph']));
    const first = ran(await runOn(rigOn(project, { host: { presetLoadDelayMs: 400 } })));
    expect(first.exitCode).toBe(4);
    expect(first.record.segments.map((s) => [s.id, s.outcome, s.category])).toEqual([
      ['the_mass', 'completed', null], ['glide_line', 'failed', 'action_failed'], ['bass_morph', 'completed', null]]);

    const rig = rigOn(project);
    const result = ran(await runOn(rig, { mode: 'resume' }));
    expect(result.exitCode).toBe(0);
    expect(startedIds(rig.events)).toEqual(['glide_line']);
    expect(result.record.segments.map((s) => [s.id, s.outcome])).toEqual([['the_mass', 'kept'],
      ['glide_line', 'completed'], ['bass_morph', 'kept']]);
  });

  it('unknown segment exits 2 before a host', async () => {
    const project = await buildProject();
    const rig = rigOn(project);
    const result = await runOn(rig, { mode: 'segments', segmentIds: ['the_mass', 'no_such_segment'] });
    expect(result).toMatchObject({ kind: 'usage', exitCode: 2 });
    expect(result.kind === 'usage' ? result.message : '').toContain("'no_such_segment'");
    expect(rig.host.spawns).toHaveLength(0);
    expect(rig.capture.calls).toHaveLength(0);
    expect(fs.existsSync(lockPath(project))).toBe(false);
  });

  it('resume with segment is refused', async () => {
    const project = await buildProject();
    const before = listTree(temp.path);
    const rig = rigOn(project);
    const refusals: Partial<RunRequest>[] = [
      { mode: 'resume', segmentIds: ['the_mass'] },
      { mode: 'segments', segmentIds: [] },
      { mode: 'segments' },
      { mode: 'resume', dryRun: true },
    ];
    for (const o of refusals) {
      const error: unknown = await rig.engine.run(requestOf(project, o)).then(() => null, (e: unknown) => e);
      expect(error, JSON.stringify(o)).toBeInstanceOf(EngineError);
      expect((error as EngineError).name_).toBe('invalid_request');
    }
    expect(rig.host.spawns).toHaveLength(0);
    expect(listTree(temp.path)).toEqual(before);
  });
});

// ---- FR-014 -----------------------------------------------------------------------------------------------------------

/**
 * The Profundum fixture's outline (tests/fixtures/demo-files/profundum/demo.json at 48 kHz): the_mass's Mass ramp
 * starts from its entry preset, bass_morph's Morph ramp from the set_parameter before it, glide_line's Glide ramp from
 * its live load_preset, the only live action. The project has no voice file, and only glide_line's first wait ends while
 * nothing sounds.
 */
const NO_VOICE = { voiceState: 'missing', source: 'file', reason: 'no_current_voice', holds: [] } as const;
const PINNED_OUTLINE: Omit<DryRunOutline, 'demoSha256'> = {
  segments: [
    { id: 'the_mass', index: 0, durationMs: 5500, durationSamples: 264000, actionCount: 7, liveActions: [],
      runTimeStarts: [{ path: '/segments/0/actions/1', parameter: 'macro.mass', clearedBy: 'entry' }],
      markers: [{ path: '/segments/0/actions/6', marker: 'mass_heavy', atMs: 5500 }],
      narration: { ...NO_VOICE, narrationSegmentId: 'the_mass_voice', holdPoints: [{ actionIndex: null, marker: null }] } },
    { id: 'bass_morph', index: 1, durationMs: 5000, durationSamples: 240000, actionCount: 8, liveActions: [],
      runTimeStarts: [{ path: '/segments/1/actions/1', parameter: 'macro.morph_position',
        clearedBy: '/segments/1/actions/0' }],
      markers: [],
      narration: { ...NO_VOICE, narrationSegmentId: 'bass_morph_voice', holdPoints: [{ actionIndex: null, marker: null }] } },
    { id: 'glide_line', index: 2, durationMs: 4000, durationSamples: 192000, actionCount: 7,
      liveActions: [{ path: '/segments/2/actions/0', type: 'load_preset', atMs: 0 }],
      runTimeStarts: [{ path: '/segments/2/actions/2', parameter: 'note.portamento',
        clearedBy: '/segments/2/actions/0' }],
      markers: [],
      narration: { ...NO_VOICE, narrationSegmentId: 'glide_line_voice',
        holdPoints: [{ actionIndex: 1, marker: null }, { actionIndex: null, marker: null }] } },
  ],
  warnings: [],
};

describe('FR-014', () => {
  it('dry run outline', async () => {
    const project = await buildProject();
    const result = await runOn(rigOn(project), { dryRun: true });
    if (result.kind !== 'dry_run') throw new Error(`expected a dry run, got ${result.kind}`);
    expect(result.outline.demoSha256).toBe(
      (await import('node:crypto')).createHash('sha256').update(fs.readFileSync(project.paths.demo)).digest('hex'));
    expect({ segments: result.outline.segments, warnings: result.outline.warnings }).toEqual(PINNED_OUTLINE);
  });

  it('dry run outline: entry parameters do not hide the action that cleared', async () => {
    const project = await buildProject({ ...PROFUNDUM, segments: PROFUNDUM.segments.map((s) => (s.id === 'bass_morph'
      ? { ...s, entry: { parameters: [{ parameterId: 'core.edge', value: 0.4 }] } } : s)) });
    const result = await runOn(rigOn(project), { dryRun: true });
    if (result.kind !== 'dry_run') throw new Error(`expected a dry run, got ${result.kind}`);
    expect(result.outline.segments[1]?.runTimeStarts).toEqual(PINNED_OUTLINE.segments[1]?.runTimeStarts);
  });
});

// ---- SC-024 -----------------------------------------------------------------------------------------------------------

const REPLAY_KINDS = ['execution-log', 'plugin-audio', 'screen-recording'];
/** What a segment with element areas leaves (specs/krate-demo-phase23/plan.md 3.6, PD6), in the order they are forgotten. */
const KINDS_WITH_AREAS = ['element-areas', ...REPLAY_KINDS];
const S2 = 'bass_morph';

/** Records element areas for a segment of a project whose validation report is current. */
async function recordAreas(project: EngineProject, key: string): Promise<void> {
  const relative = `execution/segments/${key}/element-areas.json`;
  fs.writeFileSync(path.join(project.dir, ...relative.split('/')), `areas of ${key}\n`);
  await (await openProject(project.dir, { env: project.env })).record({ kind: 'element-areas', key, path: relative });
}

/** A project recorded by a complete fake run of three segments, then `s2` (with element areas or without) removed from demo.json. */
async function projectWithOrphan(o: { readonly areas?: boolean } = {}): Promise<EngineProject> {
  const project = await buildProject();
  expect(ran(await runOn(rigOn(project))).exitCode).toBe(0);
  if (o.areas === true) await recordAreas(project, S2);
  fs.writeFileSync(project.paths.demo, `${JSON.stringify(demoWith(['the_mass', 'glide_line']), null, 2)}\n`);
  pmSeam.forgets.length = 0;
  return project;
}

function s2Files(project: EngineProject): string[] {
  return ['media/segments/bass_morph/screen-recording.mkv', 'media/segments/bass_morph/plugin-audio.wav',
    'execution/segments/bass_morph/execution-log.json'].map((p) => path.join(project.dir, ...p.split('/')));
}

async function expectOrphansForgotten(project: EngineProject, result: Extract<RunResult, { kind: 'ran' }>,
  kinds: readonly string[] = REPLAY_KINDS): Promise<void> {
  expect(pmSeam.forgets).toEqual(kinds.map((kind) => ({ kind, key: S2 })));
  expect(result.record.forgotten).toEqual(kinds.map((kind) => ({ kind, key: S2 })));
  const status = await (await openProject(project.dir, { env: project.env })).status();
  expect(status.lines.filter((l) => l.key === S2)).toEqual([]);
  expect(status.lines.filter((l) => (l.reason ?? '').includes(S2))).toEqual([]);
  for (const file of s2Files(project)) expect(fs.existsSync(file), file).toBe(true);
}

describe('SC-024: orphan replay entries', () => {
  it('orphans forgotten on full run', async () => {
    const project = await projectWithOrphan();
    const result = ran(await runOn(rigOn(project)));
    expect(result.exitCode).toBe(0);
    await expectOrphansForgotten(project, result);
  });

  it('orphans forgotten on resume', async () => {
    const project = await projectWithOrphan();
    const result = ran(await runOn(rigOn(project), { mode: 'resume' }));
    expect(result.exitCode).toBe(0);
    await expectOrphansForgotten(project, result);
  });

  it.each(['full', 'resume'] as const)('a %s run forgets the element areas too; record and event list the four', async (mode) => {
    const project = await projectWithOrphan({ areas: true });
    const rig = rigOn(project);
    const result = ran(await runOn(rig, { mode }));
    expect(result.exitCode).toBe(0);
    await expectOrphansForgotten(project, result, KINDS_WITH_AREAS);
    expect(rig.events.flatMap((e) => (e.type === 'gate_passed' ? [e.forgotten] : [])))
      .toEqual([KINDS_WITH_AREAS.map((kind) => ({ kind, key: S2 }))]);
  });

  it('resume keeps a segment whose three replay kinds are current, with element areas or without', async () => {
    const project = await buildProject(demoWith(['the_mass', S2]));
    expect(ran(await runOn(rigOn(project))).exitCode).toBe(0);
    await recordAreas(project, S2);
    pmSeam.forgets.length = 0;
    const resumed = rigOn(project);
    const result = ran(await runOn(resumed, { mode: 'resume' }));
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['kept', 'kept']);
    expect(startedIds(resumed.events)).toEqual([]);
    expect(pmSeam.forgets).toEqual([]);
  });

  it('dry run forgets nothing', async () => {
    const project = await projectWithOrphan();
    const result = await runOn(rigOn(project), { dryRun: true });
    expect(result.kind).toBe('dry_run');
    expect(pmSeam.forgets).toEqual([]);
    const pm = await openProject(project.dir, { env: project.env });
    expect(pm.entries().filter((e) => e.key === S2).map((e) => e.kind).sort()).toEqual(REPLAY_KINDS);
  });

  it('forget refused ends the run exit 4', async () => {
    const project = await projectWithOrphan();
    pmSeam.forgetFails = true;
    const rig = rigOn(project);
    const result = ran(await runOn(rig));
    expect(result.exitCode).toBe(4);
    expect(result.record.state).toBe('failed');
    expect(result.record.category).toBe('artifact_write_failed');
    expect(rig.capture.calls.filter((c) => c.method === 'start')).toHaveLength(0);
    expect(result.record.segments.map((s) => s.outcome)).toEqual(['not_run', 'not_run']);
    expect(fs.existsSync(lockPath(project))).toBe(false);
  });
});

// ---- SC-026 (resume half) ---------------------------------------------------------------------------------------------

describe('SC-026', () => {
  it('window change re-runs on resume', async () => {
    const project = await buildProject(demoWith(['the_mass']));
    const first = ran(await runOn(rigOn(project)));
    expect(first.exitCode).toBe(0);

    // The same configuration: the segment is current and its log names this run's hashes, so it is kept.
    const same = rigOn(project);
    const kept = ran(await runOn(same, { mode: 'resume' }));
    expect(kept.record.segments.map((s) => s.outcome)).toEqual(['kept']);
    expect(startedIds(same.events)).toEqual([]);

    if (project.paths.runConfiguration === null) throw new Error('no run configuration');
    fs.writeFileSync(project.paths.runConfiguration, `${JSON.stringify({ ...RUN_CONFIGURATION, audibleWindowMs: 0 },
      null, 2)}\n`);
    const changed = rigOn(project);
    const rerun = ran(await runOn(changed, { mode: 'resume' }));
    expect(rerun.record.runConfigurationSha256).not.toBe(first.record.runConfigurationSha256);
    expect(startedIds(changed.events)).toEqual(['the_mass']);
    expect(rerun.record.segments.map((s) => s.outcome)).toEqual(['completed']);
  });
});
