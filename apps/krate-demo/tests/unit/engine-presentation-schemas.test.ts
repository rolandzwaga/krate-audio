// SC-031: stage 2 judges the file with the loaded plugin's own presentation schema, and the requests of the attempts name
// it (specs/krate-demo-phase12/spec.md FR-035, FR-039, part of FR-052; plan.md section 3.11, PD22; tasks.md T051, T070).
// Every case drives `createExecutionEngine(deps).run(request)` on the fake engine host with the scripted plugin of
// tests/helpers/fake-presentation.ts, the scripted capture and vitest's fake timers. The project's snapshot stores the
// schema of tests/fixtures/demo-files/example/presentation/; the case says what the loaded plugin answers.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import type { Warning } from '../../src/engine/categories.ts';
import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo } from '../../src/engine/compile.ts';
import { createExecutionEngine } from '../../src/engine/index.ts';
import type { EngineDeps, RunResult } from '../../src/engine/index.ts';
import type { RunContext } from '../../src/engine/segment.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions } from '../helpers/fake-engine-host.ts';
import { scriptedCapture } from '../helpers/scripted-capture.ts';
import type { ScriptedCapture } from '../helpers/scripted-capture.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

// The run's context, seen where the engine hands it to the segments: `before` runs ahead of each segment.
const segments = vi.hoisted(() => ({ before: null as ((ctx: unknown) => Promise<void>) | null }));
vi.mock('../../src/engine/segment.ts', async (importOriginal) => {
  const real = await importOriginal<typeof import('../../src/engine/segment.ts')>();
  const runSegmentWithRetries: typeof real.runSegmentWithRetries = async (ctx, index) => {
    await segments.before?.(ctx);
    return real.runSegmentWithRetries(ctx, index);
  };
  return { ...real, runSegmentWithRetries };
});

const temp = useTempDir('krate-demo-p12-schemas-');
useEngineHarness();

type PluginOptions = Pick<FakeEngineHostOptions, 'presentation' | 'rung'>;

const STORED = readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument;
const CAPABILITIES = readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities;
/** On the page that shows by default, so only its absence can refuse it. */
const ELEMENT = 'main.voice_region';

const REVISION_2: PresentationSchemaDocument = { ...STORED, schemaRevision: 2 };
const RELABELLED: PresentationSchemaDocument = { ...STORED,
  elements: STORED.elements.map((e) => (e.id === ELEMENT ? { ...e, label: 'Voices' } : e)) };
const WITHOUT_ELEMENT: PresentationSchemaDocument = { ...REVISION_2,
  elements: STORED.elements.filter((e) => e.id !== ELEMENT) };

const PLAIN = oneSegmentFile([{ type: 'wait', durationMs: 1000 }]);
const PRESENTING = oneSegmentFile([
  { type: 'presentation', action: 'highlight', elementId: ELEMENT, arguments: { durationMs: 400 } },
  { type: 'wait', durationMs: 1000 },
]);

const RUN_CONFIGURATION = { schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
  capture: { videoSize: { width: 1280, height: 720 } }, retries: 1, audibleWindowMs: 250 };

interface Rig {
  readonly project: EngineProject;
  readonly host: FakeEngineHost;
  readonly capture: ScriptedCapture;
  readonly compiles: CompiledDemo[];
  /** The `onWarning` calls. */
  readonly told: Warning[];
  readonly run: () => Promise<Extract<RunResult, { kind: 'ran' }>>;
}

const hosts: FakeEngineHost[] = [];

beforeEach(() => {
  segments.before = null;
});

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
});

/** `stored` false: a snapshot made without a presentation schema. */
async function rigOn(demo: unknown, plugin: PluginOptions, stored = true): Promise<Rig> {
  const base = exampleSnapshot();
  const snapshot = stored ? { ...base, presentation: { capabilities: CAPABILITIES, schema: STORED } } : base;
  const project = await buildEngineProject(temp.path, { demo, snapshot, runConfiguration: RUN_CONFIGURATION });
  const host = fakeEngineHost({ clock: systemClock, snapshot, ...plugin });
  hosts.push(host);
  const capture = scriptedCapture({}, { clock: systemClock });
  const compiles: CompiledDemo[] = [];
  const told: Warning[] = [];
  const deps: Partial<EngineDeps> = {
    openHost: host.openHost, createCapture: () => capture, clock: systemClock,
    compile: async (validated, options) => {
      const compiled = await compile(validated, options);
      compiles.push(compiled);
      return compiled;
    },
    onWarning: (warning) => {
      told.push(warning);
    },
  };
  const run: Rig['run'] = async () => {
    const result = await driveEngine(createExecutionEngine(deps).run({ projectDir: project.dir, hostExe: project.hostExe,
      mode: 'full', dryRun: false, env: project.env, commandLine: ['krate-demo', 'run', project.dir] }));
    if (result.kind !== 'ran') throw new Error(`expected a run, got ${result.kind}: ${JSON.stringify(result).slice(0, 2000)}`);
    return result;
  };
  return { project, host, capture, compiles, told, run };
}

const starts = (rig: Rig): number => rig.capture.calls.filter((c) => c.method === 'start').length;

const methods = (rig: Rig): string[] => rig.host.sessions.flatMap((s) => s.received.map((m) => m.method));

const schemaWarnings = (warnings: readonly Warning[]): readonly Warning[] =>
  warnings.filter((w) => w.name === 'presentation_schema_differs');

function recordedReport(rig: Rig): ValidationReport {
  const file = path.join(rig.project.dir, ...expectedPath('validation-report', undefined).split('/'));
  return JSON.parse(fs.readFileSync(file, 'utf8')) as ValidationReport;
}

/** Runs `check` once, on the run's context, before its first segment. Returns whether it has run to its end. */
function beforeFirstSegment(check: (ctx: RunContext) => Promise<void>): () => boolean {
  let state: 'waiting' | 'running' | 'done' = 'waiting';
  segments.before = async (ctx) => {
    if (state !== 'waiting') return;
    state = 'running';
    await check(ctx as RunContext);
    state = 'done';
  };
  return () => state === 'done';
}

/** `ctx.revalidate` on the run's session. */
function revalidate(ctx: RunContext): ReturnType<RunContext['revalidate']> {
  if (ctx.session === null) throw new Error('the run has no session');
  return ctx.revalidate(ctx.session);
}

describe('SC-031: the stored and the live schema', () => {
  it('another live revision: one warning with both revisions, and the report names the live identity', async () => {
    const rig = await rigOn(PLAIN, { presentation: { schema: REVISION_2 } });
    const result = await rig.run();
    expect(result.exitCode).toBe(0);
    expect(starts(rig)).toBe(1);
    const [warning, ...more] = schemaWarnings(result.record.warnings);
    expect(more).toEqual([]);
    expect(warning?.segmentId).toBeNull();
    expect(warning?.message).toMatch(/stored .*revision 1\b.*revision 2\b/);
    expect(schemaWarnings(rig.told)).toEqual([warning]);
    const live = { pluginId: 'example_synth', schemaRevision: 2, schemaGeneration: 1 };
    expect(result.stage2Report?.presentationSchema).toEqual(live);
    expect(recordedReport(rig).presentationSchema).toEqual(live);
    expect(rig.compiles.map((c) => c.presentationSchema)).toEqual([live]);
  });

  it.each([
    ['other content with equal numbers', RELABELLED],
    ['another generation', { ...STORED, schemaGeneration: 2 }],
  ])('%s: one warning', async (_name, schema) => {
    const rig = await rigOn(PLAIN, { presentation: { schema } });
    const result = await rig.run();
    expect(result.exitCode).toBe(0);
    expect(schemaWarnings(result.record.warnings)).toHaveLength(1);
  });

  it('the requests that change the editor carry the live identity, not the stored one', async () => {
    const entry = { pageId: 'page.main', panels: [{ elementId: 'env.envelope_panel', expanded: true }] };
    const demo = oneSegmentFile([{ type: 'wait', durationMs: 1000 }], { segment: { entry } });
    const rig = await rigOn(demo, { presentation: { schema: { ...STORED, schemaRevision: 2, schemaGeneration: 3 } } });
    const result = await rig.run();
    expect(result.exitCode).toBe(0);
    const requests = (rig.host.sessions[0]?.presentation?.calls ?? []).flatMap((c) =>
      (c.method === 'presentation.setState' ? [c.params.request] : []));
    expect(requests.length).toBeGreaterThanOrEqual(3); // the page, the panels and the restore
    for (const request of requests) expect(request).toMatchObject({ schemaRevision: 2, schemaGeneration: 3 });
  });

  it('equal schemas, whatever the order of their members: no warning', async () => {
    const reordered = Object.fromEntries(Object.entries(STORED).reverse()) as unknown as PresentationSchemaDocument;
    const rig = await rigOn(PLAIN, { presentation: { schema: reordered } });
    const result = await rig.run();
    expect(result.exitCode).toBe(0);
    expect(schemaWarnings(result.record.warnings)).toEqual([]);
    expect(schemaWarnings(rig.told)).toEqual([]);
  });

  it('no stored schema: no warning, and the live one is what the file is validated against', async () => {
    const rig = await rigOn(PLAIN, { presentation: { schema: REVISION_2 } }, false);
    const result = await rig.run();
    expect(result.exitCode).toBe(0);
    expect(schemaWarnings(result.record.warnings)).toEqual([]);
    expect(result.stage2Report?.presentationSchema?.schemaRevision).toBe(2);
  });

  it('an element the live schema lacks: exit 1, a validation failure, 0 recordings started', async () => {
    const rig = await rigOn(PRESENTING, { presentation: { schema: WITHOUT_ELEMENT } });
    const result = await rig.run();
    expect(result.exitCode).toBe(1);
    expect(result.record.category).toBe('validation_failed');
    expect(result.stage2Report?.findings.map((f) => [f.ruleId, f.path]))
      .toEqual([['unknown_element', '/segments/0/actions/0/elementId']]);
    expect(schemaWarnings(result.record.warnings)).toHaveLength(1);
    expect(starts(rig)).toBe(0);
    expect(rig.compiles).toEqual([]);
    expect(methods(rig)).not.toContain('editor.open');
    expect(methods(rig)).toContain('host.shutdown');
  });
});

describe('FR-039: a plugin without the API', () => {
  const WITHOUT_API: readonly (readonly [string, PluginOptions])[] = [
    ['no interface', {}],
    ['another major version only', { presentation: { schema: STORED, unsupported: 'unsupported_api_version' } }],
    ['a host of rung 1', { rung: 1 }],
  ];

  it.each(WITHOUT_API)('%s: a file with presentation actions is refused', async (_name, plugin) => {
    const rig = await rigOn(PRESENTING, plugin);
    const result = await rig.run();
    expect(result.exitCode).toBe(1);
    expect(result.record.category).toBe('validation_failed');
    expect(result.stage2Report?.findings.map((f) => f.ruleId)).toEqual(['presentation_unavailable']);
    expect(result.stage2Report?.presentationSchema).toBeUndefined();
    expect(starts(rig)).toBe(0);
  });

  it.each(WITHOUT_API)('%s: a file without them runs, without a warning', async (_name, plugin) => {
    const rig = await rigOn(PLAIN, plugin);
    const result = await rig.run();
    expect(result.exitCode).toBe(0);
    expect(starts(rig)).toBe(1);
    expect(schemaWarnings(result.record.warnings)).toEqual([]);
    expect(methods(rig)).not.toContain('presentation.getSchema');
  });
});

describe('a plugin that does not give its schema', () => {
  it('its refusal is the reason in the finding of a file with presentation actions', async () => {
    const rig = await rigOn(PRESENTING, { presentation: { schema: STORED, script: (call) =>
      (call.method === 'presentation.getSchema'
        ? { refuse: { code: 'action_execution_failed', message: 'scripted refusal' } } : undefined) } });
    const result = await rig.run();
    expect(result.exitCode).toBe(1);
    expect(result.stage2Report?.findings.map((f) => f.ruleId)).toEqual(['presentation_unavailable']);
    expect(result.stage2Report?.findings[0]?.message).toContain('scripted refusal');
    expect(schemaWarnings(result.record.warnings)).toEqual([]);
    expect(starts(rig)).toBe(0);
  });

  it('a failed transport ends the run as host_start_failed, before any recording', async () => {
    const rig = await rigOn(PLAIN, { presentation: { schema: STORED, script: () => ({ transportFails: true }) } });
    const result = await rig.run();
    expect(result.exitCode).toBe(6);
    expect(result.record.reason).toBe('host_start_failed');
    expect(starts(rig)).toBe(0);
    expect(methods(rig)).toContain('host.shutdown');
  });
});

describe('revalidate (FR-052, PD22)', () => {
  /** A plugin whose next instance has the schema that `next` is by then. */
  function changingPlugin(): { next: PresentationSchemaDocument; readonly options: PluginOptions } {
    const plugin = {
      next: STORED,
      options: { presentation: {
        get schema() {
          return plugin.next;
        },
      } },
    };
    return plugin;
  }

  it('resets the plugin before it asks for the schema, and replaces the compile result and the report', async () => {
    const plugin = changingPlugin();
    const rig = await rigOn(PLAIN, plugin.options);
    const checked = beforeFirstSegment(async (ctx) => {
      const reportBefore = ctx.validationReportSha256;
      expect(ctx.compiled).toBe(rig.compiles[0]);
      // The running instance counts on to generation 2; the next instance starts at 1 again.
      rig.host.sessions[0]?.presentation?.changeSchema(REVISION_2);
      plugin.next = REVISION_2;
      const from = methods(rig).length;

      expect(await revalidate(ctx)).toEqual({ ok: true });
      expect(methods(rig).slice(from)).toEqual(['state.apply', 'presentation.getCapabilities', 'presentation.getSchema']);
      expect(rig.compiles).toHaveLength(2);
      expect(ctx.compiled).toBe(rig.compiles[1]);
      expect(ctx.compiled.presentationSchema).toEqual({ pluginId: 'example_synth', schemaRevision: 2, schemaGeneration: 1 });
      expect(ctx.validationReportSha256).not.toBe(reportBefore);
      expect(recordedReport(rig).presentationSchema?.schemaRevision).toBe(2);
    });
    const result = await rig.run();
    expect(checked()).toBe(true);
    expect(result.exitCode).toBe(0);
    expect(starts(rig)).toBe(1);
    expect(result.stage2Report?.presentationSchema?.schemaRevision).toBe(2);
    expect(schemaWarnings(result.record.warnings)).toHaveLength(1);
  });

  it('a schema that still differs is warned of once per run', async () => {
    const rig = await rigOn(PLAIN, { presentation: { schema: REVISION_2 } });
    const checked = beforeFirstSegment(async (ctx) => {
      expect(await revalidate(ctx)).toEqual({ ok: true });
      expect(await revalidate(ctx)).toEqual({ ok: true });
    });
    const result = await rig.run();
    expect(checked()).toBe(true);
    expect(rig.compiles).toHaveLength(3);
    expect(schemaWarnings(result.record.warnings)).toHaveLength(1);
    expect(schemaWarnings(rig.told)).toHaveLength(1);
  });

  it("a file that the new schema refuses is a validation stop, and its report is the run's", async () => {
    const plugin = changingPlugin();
    const rig = await rigOn(PRESENTING, plugin.options);
    let answer: Awaited<ReturnType<typeof revalidate>> | null = null;
    // What an attempt makes of the stop is the retry loop's (T073), so this run ends here.
    segments.before = async (ctx) => {
      plugin.next = WITHOUT_ELEMENT;
      answer = await revalidate(ctx as RunContext);
      throw new Error('scripted end of the run');
    };
    const result = await rig.run();
    expect(answer).toEqual({ stop: { kind: 'validation' } });
    expect(rig.compiles).toHaveLength(1);
    expect(result.stage2Report?.valid).toBe(false);
    expect(result.stage2Report?.findings.map((f) => f.ruleId)).toEqual(['unknown_element']);
    expect(starts(rig)).toBe(0);
  });
});
