// The engine tests' `RunContext` builder (specs/krate-demo-phase10/tasks.md correction 5 and T033; T040 may extend it):
// a `RunContext` (src/engine/segment.ts) over `buildEngineProject` (tests/helpers/engine-project.ts), the Profundum
// fixture demo compiled as tests/unit/engine-pieces.test.ts does, a real `RunControl`, a `RunJournal` whose listeners
// collect the events, the fake engine host (tests/helpers/fake-engine-host.ts) as `openHost` and the scripted capture
// (tests/helpers/scripted-capture.ts) as `capture`. `openTestSession` opens one host session on the fake and returns
// its `SessionHandle` (plan section 3.5 `openSession` steps 2 to 4, without the bundle check and the events), for tests
// of modules that take a session before `openSession` exists. Everything is written below `root`.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';

import { afterEach, beforeEach, vi } from 'vitest';

import type { CaptureController } from '../../src/capture/index.ts';
import type { Clock } from '../../src/host/clock.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { StateBlob } from '../../src/host/types.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { serializeReport } from '../../src/validator/report.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { compile } from '../../src/engine/compile.ts';
import { RunControl } from '../../src/engine/control.ts';
import { nodeEngineFs } from '../../src/engine/fs.ts';
import type { EngineDeps, RunRequest } from '../../src/engine/index.ts';
import { RunJournal } from '../../src/engine/jobs.ts';
import type { RunEvent } from '../../src/engine/jobs.ts';
import type { RunConfigurationFile } from '../../src/engine/run-configuration.ts';
import type { RunContext, SessionHandle } from '../../src/engine/segment.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { adapterMaps } from '../../src/metadata/views.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { DEMO_FILES_DIR } from './demo-files.ts';
import { buildEngineProject } from './engine-project.ts';
import type { EngineProject } from './engine-project.ts';
import { fakeEngineHost } from './fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions } from './fake-engine-host.ts';
import { fixtureImporter } from './fixture-importer.ts';
import { SCRIPTED_VIDEO, scriptedCapture } from './scripted-capture.ts';
import type { CaptureScript, ScriptedCapture } from './scripted-capture.ts';

/** A run id of the PD6 form `<yyyymmddThhmmssZ>-<4 hex>`. */
export const TEST_RUN_ID = '20261219T120000Z-ab12';

/** The run configuration every context starts from: DS17's process defaults, a 1280 x 720 capture, plan defaults. */
export const TEST_RUN_CONFIGURATION: RunConfigurationFile = {
  schemaVersion: 1,
  process: DEFAULT_RUN_CONFIGURATION,
  capture: { videoSize: { width: 1280, height: 720 } },
  retries: 1,
  audibleWindowMs: 250,
};

export interface RunContextOverrides {
  /** demo.json (as `buildEngineProject` writes it); default: the Profundum fixture's bytes. */
  readonly demo?: unknown;
  /** The plugin's snapshot, the fake host's too (default: the Profundum copy). */
  readonly snapshot?: Snapshot;
  /**
   * The presentation documents the demo is validated with (default: none, as for a plugin without the API). What the
   * loaded plugin itself answers is `host.presentation`.
   */
  readonly live?: Pick<ValidationContext, 'presentationSchema' | 'presentationCapabilities'>;
  /** Members replacing `TEST_RUN_CONFIGURATION`'s. */
  readonly cfg?: Partial<RunConfigurationFile>;
  /** The fake engine host's options (its clock defaults to `clock`). */
  readonly host?: FakeEngineHostOptions;
  /** The scripted capture's script. */
  readonly capture?: CaptureScript;
  /** Default `systemClock`, which vitest's fake timers drive. */
  readonly clock?: Clock;
  /** Seams replacing the ones built here. */
  readonly deps?: Partial<EngineDeps>;
  /** Members replacing the request built here. */
  readonly request?: Partial<RunRequest>;
  /** Wraps each opened session's adapter (T040): `sessionIndex` counts the `openHost` calls from 0. */
  readonly wrapHost?: (host: HostAdapter, sessionIndex: number) => HostAdapter;
  /** Wraps the capture the context hands the engine as `ctx.capture` (T040); `capture` stays the scripted one. */
  readonly wrapCapture?: (capture: ScriptedCapture) => CaptureController;
  /**
   * T040: each `start` runs on a scripted capture of its own (script entry n for start n), as the real controller
   * leaves no take behind when its host died: the scripted fake's abort rejects on an ended host and keeps that take.
   */
  readonly capturePerTake?: boolean;
}

export interface TestRunContext {
  readonly ctx: RunContext;
  readonly project: EngineProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  /** Every event the journal delivered to its listener, in order. */
  readonly events: RunEvent[];
  /** Every listener error the journal reported. */
  readonly listenerErrors: string[];
  /** The stage-2 report the demo validated with (T040: `prepareTestRun` writes and records it). */
  readonly report: ValidationReport;
}

/** The engine's state hash (plan section 3.5 `openSession` step 4): over the two parts' SHA-256. */
export function testStateSha256(blob: StateBlob): string {
  return createHash('sha256').update(`${blob.component.sha256}\n${blob.controller.sha256}`).digest('hex');
}

export async function makeRunContext(root: string, overrides: RunContextOverrides = {}): Promise<TestRunContext> {
  const clock = overrides.clock ?? systemClock;
  const cfg: RunConfigurationFile = { ...TEST_RUN_CONFIGURATION, ...overrides.cfg };
  const demo = overrides.demo ?? fs.readFileSync(path.join(DEMO_FILES_DIR, 'profundum', 'demo.json'));
  const given = overrides.snapshot === undefined ? {} : { snapshot: overrides.snapshot };
  const project = await buildEngineProject(root, { demo, ...given });

  const { snapshot } = project;
  const pluginBuild = { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 };
  const result = validateDemo(new Uint8Array(fs.readFileSync(project.paths.demo)), {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(project.paths.snapshot)),
    pluginBuild,
    runConfiguration: cfg.process,
    ...overrides.live,
  });
  if (result.validated === undefined) {
    throw new Error(`makeRunContext: the demo did not validate: ${JSON.stringify(result.report.findings)}`);
  }
  const compiled = await compile(result.validated, { demoFilePath: project.paths.demo,
    sampleRate: cfg.process.sampleRate, blockSize: cfg.process.blockSize });

  const host = fakeEngineHost({ clock, ...given, ...overrides.host });
  const capture = overrides.capturePerTake === true ? perTakeCapture(overrides.capture ?? {}, clock)
    : scriptedCapture(overrides.capture ?? {}, { clock });
  const { wrapHost } = overrides;
  let opened = 0;
  const deps: EngineDeps = {
    openHost: wrapHost === undefined ? host.openHost : async (options) => {
      const index = opened;
      opened += 1;
      return wrapHost(await host.openHost(options), index);
    },
    createCapture: () => capture,
    validate: validateDemo,
    compile,
    clock,
    fs: nodeEngineFs,
    createNarration: () => fixtureImporter(),
    frameSource: () => host.frameSource(SCRIPTED_VIDEO),
    neededAreas: (seg) => seg.neededAreas ?? [],
    ...overrides.deps,
  };
  const request: RunRequest = {
    projectDir: project.dir, hostExe: project.hostExe, mode: 'full', dryRun: false, env: project.env,
    commandLine: ['krate-demo', 'run', project.dir], ...overrides.request,
  };
  const events: RunEvent[] = [];
  const listenerErrors: string[] = [];
  const journal = new RunJournal(project.dir, TEST_RUN_ID, deps.fs, clock, {
    listeners: new Set([(event: RunEvent) => {
      events.push(event);
    }]),
    onError: (message) => {
      listenerErrors.push(message);
    },
  });

  const ctx: RunContext = {
    request,
    deps,
    cfg,
    cfgSha256: sha256Hex(`${JSON.stringify(cfg, null, 2)}\n`),
    runId: TEST_RUN_ID,
    projectDir: project.dir,
    demoFilePath: project.paths.demo,
    pm: project.pm,
    snapshot,
    pluginBuild,
    bundlePath: project.module,
    validationReportSha256: sha256Hex(`${JSON.stringify(result.report, null, 2)}\n`),
    compiled,
    capture: overrides.wrapCapture === undefined ? capture : overrides.wrapCapture(capture),
    control: new RunControl(),
    journal,
    session: null,
    sessions: [],
    warnings: [],
    narration: new Map(),
    narrationWarnings: new Map(),
    revalidate: () => Promise.resolve({ ok: true }),
  };
  return { ctx, project, host, capture, events, listenerErrors, report: result.report };
}

/** One scripted capture per take (`RunContextOverrides.capturePerTake`), its calls and records joined in call order. */
function perTakeCapture(script: CaptureScript, clock: Clock): ScriptedCapture {
  const takes: ScriptedCapture[] = [];
  const listeners = new Set<Parameters<CaptureController['onEvent']>[0]>();
  const first = scriptedCapture(script, { clock });
  const latest = (): ScriptedCapture => takes.at(-1) ?? first;
  return {
    component: 'capture',
    get calls() {
      return [...first.calls.filter((c) => c.method === 'preflight'), ...takes.flatMap((t) => t.calls)]
        .sort((a, b) => a.atMs - b.atMs);
    },
    get records() {
      return takes.flatMap((t) => t.records);
    },
    preflight: (env) => first.preflight(env),
    start(take) {
      const entry = script.attempts?.[takes.length] ?? {};
      const next = scriptedCapture({ ...script, attempts: [entry] }, { clock });
      for (const listener of listeners) next.onEvent(listener);
      takes.push(next);
      return next.start(take);
    },
    finish: (content) => latest().finish(content),
    abort: (reason) => latest().abort(reason),
    status: () => latest().status(),
    onEvent(listener) {
      listeners.add(listener);
      const offs = takes.map((t) => t.onEvent(listener));
      return () => {
        listeners.delete(listener);
        for (const off of offs) off();
      };
    },
  };
}

/**
 * T040: what `runEngine` does before its first segment (plan section 3.4 steps 7 and 11), for tests that drive
 * `runSegmentWithRetries` directly: `demo-file` recorded, the report written to `validation/validation-report.json`
 * and recorded (the replay gate), and the run record created with every segment `pending`.
 */
export async function prepareTestRun(rc: TestRunContext): Promise<void> {
  const { ctx, report } = rc;
  await ctx.pm.record({ kind: 'demo-file', path: expectedPath('demo-file', undefined) });
  const reportPath = expectedPath('validation-report', undefined);
  const reportFile = path.join(ctx.projectDir, ...reportPath.split('/'));
  fs.mkdirSync(path.dirname(reportFile), { recursive: true });
  fs.writeFileSync(reportFile, serializeReport(report));
  await ctx.pm.record({ kind: 'validation-report', path: reportPath });
  await ctx.journal.update((draft) => {
    draft.mode = ctx.request.mode;
    draft.segmentIds = ctx.compiled.segments.map((s) => s.id);
    draft.commandLine = [...ctx.request.commandLine];
    draft.demoSha256 = ctx.compiled.demoSha256;
    draft.runConfigurationSha256 = ctx.cfgSha256;
    draft.segments = ctx.compiled.segments.map((s) => ({ id: s.id, index: s.index, outcome: 'pending' as const,
      category: null, reason: null, attempts: [] }));
  });
}

// ---- Driving the engine on vitest's fake clock (T040) ---------------------------------------------------------------

/** Lets `rounds` rounds of I/O and immediates run (the fake host process answers on them). */
export async function settleEngine(rounds = 20): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

/** Moves the fake clock `ms` forward, then settles. */
export async function advanceEngineClock(ms: number): Promise<void> {
  await vi.advanceTimersByTimeAsync(ms);
  await settleEngine();
}

/**
 * Runs `promise` to settlement, moving the fake clock 10 ms at a time (the take poll looks once per step); `each` runs
 * after every step (a test's hook at a moment it watches for). Real time only bounds it (60 s).
 */
export async function driveEngine<T>(promise: Promise<T>, each?: () => void | Promise<void>): Promise<T> {
  let settled: { ok: true; value: T } | { ok: false; error: unknown } | undefined;
  promise.then((value) => {
    settled = { ok: true, value };
  }, (error: unknown) => {
    settled = { ok: false, error };
  });
  const deadline = Date.now() + 60_000;
  for (;;) {
    await settleEngine(2);
    const s = settled;
    if (s !== undefined) {
      if (!s.ok) throw s.error;
      return s.value;
    }
    if (Date.now() > deadline) throw new Error('driveEngine: gave up (the call never settled)');
    await vi.advanceTimersByTimeAsync(10);
    await each?.();
  }
}

/**
 * Fake timers for every case of the calling file, and after each case every fake host process of the contexts
 * `track` was given ended, so no session outlives its case. Returns `track`.
 */
export function useEngineHarness(): (rc: TestRunContext) => TestRunContext {
  let tracked: TestRunContext[] = [];
  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
  });
  afterEach(async () => {
    const all = tracked;
    tracked = [];
    for (const rc of all) {
      for (const session of rc.host.sessions) if (!session.exited) session.process.exitWith(1, null);
      const deadline = Date.now() + 5000;
      while (!rc.host.sessions.every((s) => s.exited) && Date.now() < deadline) await advanceEngineClock(10);
      await settleEngine();
    }
    vi.useRealTimers();
  });
  return (rc) => {
    tracked.push(rc);
    return rc;
  };
}

/**
 * Opens host session `ctx.sessions.length + 1` through `ctx.deps.openHost` with the snapshot's adapter maps, its record
 * and work directories at `execution/runs/<runId>/host-sessions/<n>/{record,work}`, and captures its baseline. The
 * handle becomes `ctx.session` and joins `ctx.sessions`. Drive it on the fake clock (the open awaits the host).
 */
export async function openTestSession(rc: TestRunContext): Promise<SessionHandle> {
  const { ctx, project } = rc;
  const number = ctx.sessions.length + 1;
  const sessionDir = path.join(ctx.projectDir, 'execution', 'runs', ctx.runId, 'host-sessions', String(number));
  const recordDir = path.join(sessionDir, 'record');
  const workDir = path.join(sessionDir, 'work');
  for (const dir of [recordDir, workDir]) fs.mkdirSync(dir, { recursive: true });
  const maps = adapterMaps(ctx.snapshot);
  const host = await ctx.deps.openHost({
    hostExe: ctx.request.hostExe, modulePath: project.module, parameterMap: maps.parameterMap,
    presetMap: maps.presetMap, recordDir, workDir, env: ctx.request.env, clock: ctx.deps.clock,
  });
  const baseline = await host.captureState();
  const session: SessionHandle = {
    number, host, recordDir, workDir, baseline, baselineSha256: testStateSha256(baseline), ready: null, ended: false,
  };
  ctx.sessions.push(session);
  ctx.session = session;
  return session;
}
