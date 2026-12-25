// SC-021: `krate-demo presentation <operation>` in-process against the scripted plugin of the fake engine host
// (specs/krate-demo-phase12/plan.md section 3.14, PD15; spec FR-054 to FR-057, FR-070; tasks.md T042). Every case runs on
// vitest's fake clock, moved by `driveEngine`; the project, its bundle and the stand-in host live in the test's temp
// directory. The session directory is the command's own, under os.tmpdir(): each case reads its path from the options
// `openHostSession` was given, and the ones the command keeps are removed here. Wrong usage is presentation-usage.test.ts's.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { afterEach, describe, expect, it, vi } from 'vitest';

import { presentationCommand } from '../../src/cli/presentation.ts';
import type { PresentationOutput } from '../../src/cli/presentation.ts';
import type { SignalSeam } from '../../src/cli/run-command.ts';
import type { CliIo } from '../../src/cli/run.ts';
import { systemClock } from '../../src/host/clock.ts';
import type { ContractError, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import type { HostSessionOptions } from '../../src/host/types.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildEngineProject } from '../helpers/engine-project.ts';
import type { EngineProject } from '../helpers/engine-project.ts';
import { driveEngine, settleEngine, useEngineHarness } from '../helpers/engine-run-context.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import type { FakeEngineHost, FakeEngineHostOptions, FakeEngineSession } from '../helpers/fake-engine-host.ts';
import type { FakePresentation, FakePresentationCall, FakePresentationOptions } from '../helpers/fake-presentation.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** The options of every `openHostSession` call of the case: the only place `zoomSeed` and the work directory show. */
const opened = vi.hoisted(() => ({ options: [] as HostSessionOptions[] }));

vi.mock('../../src/host/index.ts', async (importOriginal) => {
  const real = await importOriginal<typeof import('../../src/host/index.ts')>();
  const openHostSession: typeof real.openHostSession = (options) => {
    opened.options.push(options);
    return real.openHostSession(options);
  };
  return { ...real, openHostSession };
});

const temp = useTempDir('krate-demo-p12-presentation-cli-');
useEngineHarness();

const SCHEMA = JSON.parse(
  fs.readFileSync(path.join(DEMO_FILES_DIR, 'example', 'presentation', 'schema.json'), 'utf8'),
) as PresentationSchemaDocument;
/** The schema's tab that is selected at the start; it can be highlighted. */
const TAB = 'page.main';
const HIGHLIGHT = ['perform_presentation_action', '--element', TAB, '--action', 'highlight'];
const HIGHLIGHT_STEP = `perform_presentation_action:${TAB}:highlight`;
const SELECT_STEP = 'perform_presentation_action:page.filter:select';

const SEEDS = [{ relativePath: 'Krate Audio/Example/update.json', content: '{"checked":0}', sessionStartKeys: ['checked'] }];
const ZOOM_SEED = { relativePath: 'Krate Audio/Example/editor.json', key: 'zoom', steps: [1, 1.5, 2] };
const RUN_CONFIGURATION = { schemaVersion: 1, process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
  capture: { videoSize: { width: 1280, height: 720 } } };
const SEEDED = { ...RUN_CONFIGURATION, seeds: SEEDS, zoomSeed: ZOOM_SEED };

const FAILED: ContractError = { code: 'action_execution_failed', message: 'The view is gone.' };

// ---- The rig -----------------------------------------------------------------------------------------------------------

type SignalName = Parameters<SignalSeam['on']>[0];

interface TestSignals extends SignalSeam {
  raise(name: SignalName): void;
  bound(): number;
}

function testSignals(): TestSignals {
  const handlers = new Set<{ readonly name: SignalName; readonly handler: () => void }>();
  return {
    on: (name, handler) => {
      handlers.add({ name, handler });
    },
    off: (name, handler) => {
      for (const h of handlers) if (h.name === name && h.handler === handler) handlers.delete(h);
    },
    raise: (name) => {
      for (const h of [...handlers]) if (h.name === name) h.handler();
    },
    bound: () => handlers.size,
  };
}

interface RigOptions {
  /** What the scripted plugin does; null: a plugin without the API. */
  readonly plugin?: Partial<FakePresentationOptions> | null;
  readonly host?: Omit<FakeEngineHostOptions, 'presentation' | 'clock'>;
  /** Default `SEEDED`; null: the project has no run-configuration.json. */
  readonly runConfiguration?: unknown;
}

interface Result { readonly code: number; readonly stdout: string; readonly stderr: string }

interface Rig {
  readonly project: EngineProject;
  readonly host: FakeEngineHost;
  readonly signals: TestSignals;
  /** Runs `presentation <operation> <dir> --host <exe> [options]`, `each` after every 10 ms of the fake clock. */
  run(args: readonly string[], each?: () => void): Promise<Result>;
}

const hosts: FakeEngineHost[] = [];

afterEach(async () => {
  for (const host of hosts.splice(0)) {
    for (const s of host.sessions) if (!s.exited) s.process.exitWith(1, null);
  }
  await settleEngine();
  for (const options of opened.options.splice(0)) fs.rmSync(sessionDirOf(options), { recursive: true, force: true });
});

/** The command's session directory: the one new directory under os.tmpdir() that holds the work directory. */
function sessionDirOf(options: HostSessionOptions | undefined): string {
  if (options === undefined) throw new Error('no session was opened');
  const name = path.relative(os.tmpdir(), options.workDir).split(path.sep)[0] ?? '';
  if (!name.startsWith('krate-demo-presentation-')) throw new Error(`${options.workDir} is not in a directory of the command`);
  return path.join(os.tmpdir(), name);
}

async function rig(o: RigOptions = {}): Promise<Rig> {
  const runConfiguration = o.runConfiguration === undefined ? SEEDED : o.runConfiguration;
  const project = await buildEngineProject(temp.path, { demo: {}, ...(runConfiguration === null ? {} : { runConfiguration }) });
  const host = fakeEngineHost({
    ...o.host, clock: systemClock, ...(o.plugin === null ? {} : { presentation: { schema: SCHEMA, ...o.plugin } }),
  });
  hosts.push(host);
  const signals = testSignals();
  return {
    project, host, signals,
    run: async ([operation = '', ...options], each) => {
      const out: string[] = [];
      const err: string[] = [];
      const io: CliIo = { cwd: temp.path, env: project.env, stdout: (t) => out.push(t), stderr: (t) => err.push(t), signals };
      const code = await driveEngine(presentationCommand([operation, project.dir, '--host', project.hostExe, ...options], io,
        { launcher: host.launcher, clock: systemClock }), each);
      return { code, stdout: out.join(''), stderr: err.join('') };
    },
  };
}

function theSession(r: Rig): FakeEngineSession {
  const [session, ...more] = r.host.sessions;
  if (session === undefined || more.length > 0) throw new Error(`expected one host, ${String(r.host.sessions.length)} started`);
  return session;
}

function thePlugin(r: Rig): FakePresentation {
  const { presentation } = theSession(r);
  if (presentation === null) throw new Error('the session has no scripted plugin');
  return presentation;
}

/** The plugin's requests in order, without the `presentation.` prefix. */
function asked(r: Rig): string[] {
  return thePlugin(r).calls.map((c) => c.method.replace('presentation.', ''));
}

function callAt(r: Rig, method: FakePresentationCall['method'], index = 0): FakePresentationCall {
  const call = thePlugin(r).calls.filter((c) => c.method === method)[index];
  if (call === undefined) throw new Error(`no ${method} number ${String(index)}`);
  return call;
}

function editorsOpened(r: Rig): number {
  return theSession(r).received.filter((m) => m.method === 'editor.open').length;
}

/** The one JSON document on stdout: one line, LF at the end. */
function documentOf(result: Result): PresentationOutput {
  expect(result.stdout.endsWith('}\n')).toBe(true);
  expect(result.stdout.trimEnd()).not.toContain('\n');
  return JSON.parse(result.stdout) as PresentationOutput;
}

/** Every host ended, the signals are free again and the session directory is gone. */
function expectCleanedUp(r: Rig): void {
  expect(theSession(r).exited).toBe(true);
  expect(r.signals.bound()).toBe(0);
  expect(fs.existsSync(sessionDirOf(opened.options[0]))).toBe(false);
}

// ---- The cases ---------------------------------------------------------------------------------------------------------

describe('SC-021 the document (FR-054, FR-070)', () => {
  it('holds the first answer and the final record, and the project directory is as before', async () => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { delayMs: 300 } : undefined) } });
    const before = listTree(r.project.dir);

    const result = await r.run([...HIGHLIGHT, '--style', 'demo_focus', '--duration-ms', '90000']);

    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    const document = documentOf(result);
    expect(document).toMatchObject({
      schemaVersion: 1, operation: 'perform_presentation_action', before: [],
      record: { operationId: 1, operation: 'perform_presentation_action', status: 'completed', elementId: TAB },
    });
    expect(document.answer).toMatchObject({ operationId: 1, status: 'accepted' });
    expect(document.timedOut).toBeUndefined();
    expect(callAt(r, 'presentation.performAction').params).toEqual({
      request: { elementId: TAB, action: 'highlight', arguments: { style: 'demo_focus', durationMs: 90000 } },
    });
    // The default of --timeout-ms goes to the wait, and what was changed is reset before the host ends.
    expect(callAt(r, 'presentation.waitForOperation').params).toEqual({ operationId: 1, timeoutMs: 5000 });
    expect(asked(r)).toEqual(['getCapabilities', 'performAction', 'waitForOperation', 'resetState', 'waitForOperation']);
    expect(theSession(r).received.at(-1)?.method).toBe('host.shutdown');
    expect(listTree(r.project.dir)).toEqual(before);
    expectCleanedUp(r);
  });

  // [arguments, whether an editor opens, a member of the answer]
  const EIGHT: readonly (readonly [readonly string[], boolean, Readonly<Record<string, unknown>>])[] = [
    [['get_presentation_schema'], false, { pluginId: SCHEMA.pluginId, schemaRevision: SCHEMA.schemaRevision }],
    [['get_presentation_capabilities'], false, { pluginId: SCHEMA.pluginId, capabilities: SCHEMA.capabilities }],
    [['get_presentation_state', '--element', TAB], true, { state: { elements: { [TAB]: { selected: true } } } }],
    [HIGHLIGHT, true, { operationId: 1 }],
    [['set_presentation_state', '--change', 'page.filter:selected=true'], true, { results: [{ outcome: 'applied' }] }],
    [['clear_all_highlights'], true, { operationId: 1 }],
    [['reset_presentation_state'], true, { operationId: 1 }],
    [['wait_for_presentation_operation', '--before', HIGHLIGHT_STEP], true, { operationId: 1, status: 'completed' }],
  ];

  it.each(EIGHT)('%j exits 0', async (args, editor, answer) => {
    const r = await rig();
    const result = await r.run(args);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    expect(documentOf(result).answer).toMatchObject(answer);
    expect(editorsOpened(r)).toBe(editor ? 1 : 0);
    expectCleanedUp(r);
  });

  it('get_presentation_state without --element asks for every element', async () => {
    const r = await rig();
    const document = documentOf(await r.run(['get_presentation_state']));
    expect(callAt(r, 'presentation.getState').params).toEqual({ request: {} });
    const { state } = document.answer as { state: { elements: Record<string, unknown> } };
    expect(Object.keys(state.elements)).toHaveLength(SCHEMA.elements.length);
  });

  it('a reset is not followed by a second one', async () => {
    const r = await rig();
    expect((await r.run(['reset_presentation_state', '--before', HIGHLIGHT_STEP])).code).toBe(0);
    expect(asked(r).filter((m) => m === 'resetState')).toHaveLength(1);
  });
});

describe('SC-021 exit 1: the plugin answered with an error, or the operation did not complete (FR-056, FR-070)', () => {
  it('an unknown element prints unknown_element', async () => {
    const r = await rig();
    const result = await r.run(['perform_presentation_action', '--element', 'page.nowhere', '--action', 'select']);
    expect(result.code).toBe(1);
    expect(documentOf(result)).toMatchObject({
      answer: { status: 'failed', error: { code: 'unknown_element' } }, record: { status: 'failed' },
    });
    expect(result.stderr).toContain('unknown_element');
    expectCleanedUp(r);
  });

  it('a refused query prints the error', async () => {
    const r = await rig();
    const result = await r.run(['get_presentation_state', '--element', 'page.nowhere']);
    expect(result.code).toBe(1);
    const document = documentOf(result);
    expect(document.answer).toMatchObject({ error: { code: 'unknown_element', elementId: 'page.nowhere' } });
    expect(document.record).toBeUndefined();
  });

  it('an operation that ends failed', async () => {
    const r = await rig({ plugin: {
      script: (c) => (c.method === 'presentation.performAction' ? { delayMs: 50, end: FAILED } : undefined),
    } });
    const result = await r.run(HIGHLIGHT);
    expect(result.code).toBe(1);
    expect(documentOf(result)).toMatchObject({
      answer: { status: 'accepted' }, record: { status: 'failed', error: { code: 'action_execution_failed' } },
    });
  });

  it('an operation that ends cancelled', async () => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { delayMs: 500 } : undefined) } });
    let closed = false;
    const result = await r.run(HIGHLIGHT, () => {
      const plugin = r.host.sessions[0]?.presentation;
      if (closed || plugin?.calls.some((c) => c.method === 'presentation.waitForOperation') !== true) return;
      closed = true;
      plugin.editorClosed();
    });
    expect(result.code).toBe(1);
    expect(documentOf(result).record).toMatchObject({ status: 'cancelled', error: { reason: 'editor_closed' } });
  });

  it.each([[[], 5000], [['--timeout-ms', '700'], 700]] as const)('the time is up with %j', async (options, timeoutMs) => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { end: 'never' } : undefined) } });
    const result = await r.run([...HIGHLIGHT, ...options]);
    expect(result.code).toBe(1);
    expect(documentOf(result)).toMatchObject({ timedOut: true, record: { status: 'accepted' } });
    const waited = callAt(r, 'presentation.resetState').ms - callAt(r, 'presentation.waitForOperation').ms;
    expect(waited).toBeGreaterThanOrEqual(timeoutMs);
    expect(waited).toBeLessThan(timeoutMs + 100);
    expectCleanedUp(r);
  });

  it('wait_for_presentation_operation goes by the same rule', async () => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { end: 'never' } : undefined) } });
    const result = await r.run(['wait_for_presentation_operation', '--before', HIGHLIGHT_STEP, '--timeout-ms', '200']);
    expect(result.code).toBe(1);
    expect(documentOf(result)).toMatchObject({ timedOut: true, record: { operationId: 1, status: 'accepted' } });
  });

  it('an identifier the plugin does not keep, without an editor', async () => {
    const r = await rig({ runConfiguration: null });
    const result = await r.run(['wait_for_presentation_operation', '--operation-id', '7']);
    expect(result.code).toBe(1);
    expect(documentOf(result).answer).toMatchObject({ error: { code: 'invalid_action_arguments' } });
    expect(callAt(r, 'presentation.waitForOperation').params).toEqual({ operationId: 7, timeoutMs: 5000 });
    expect(editorsOpened(r)).toBe(0);
  });
});

describe('SC-021 a plugin without the API (FR-056)', () => {
  it('get_presentation_capabilities exits 0 with the empty report', async () => {
    const r = await rig({ plugin: null });
    const result = await r.run(['get_presentation_capabilities']);
    expect(result).toMatchObject({ code: 0, stderr: '' });
    expect(documentOf(result)).toEqual({
      schemaVersion: 1, operation: 'get_presentation_capabilities', before: [],
      answer: { supported: false, reason: 'no_interface' },
    });
  });

  it.each([
    ['get_presentation_schema'], ['get_presentation_state'], ['clear_all_highlights'], ['reset_presentation_state'],
    ['set_presentation_state', '--change', `${TAB}:highlighted=true`], HIGHLIGHT,
    ['wait_for_presentation_operation', '--operation-id', '1'],
  ].map((args) => [args] as const))('%j exits 1', async (args) => {
    const r = await rig({ plugin: { unsupported: 'unsupported_api_version' } });
    const result = await r.run(args);
    expect(result.code).toBe(1);
    expect(documentOf(result).answer).toEqual({ supported: false, reason: 'unsupported_api_version' });
    expect(result.stderr).toContain('unsupported_api_version');
    expectCleanedUp(r);
  });
});

describe('SC-021 --before (FR-055, FR-070)', () => {
  it('each step is waited for before the next request', async () => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { delayMs: 120 } : undefined) } });
    const result = await r.run(['get_presentation_state', '--before', HIGHLIGHT_STEP, '--before', 'clear_all_highlights',
      '--before', SELECT_STEP]);
    expect(result.code).toBe(0);
    expect(asked(r)).toEqual(['getCapabilities', 'performAction', 'waitForOperation', 'clearAllHighlights', 'waitForOperation',
      'performAction', 'waitForOperation', 'getState', 'resetState', 'waitForOperation']);
    const document = documentOf(result);
    expect(document.before.map((b) => [b.step, b.record?.status])).toEqual([
      [HIGHLIGHT_STEP, 'completed'], ['clear_all_highlights', 'completed'], [SELECT_STEP, 'completed'],
    ]);
    expect(document.answer).toMatchObject({ state: { selectedTab: 'page.filter' } });
  });

  it('only the last step before wait_for_presentation_operation is left to that operation', async () => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { delayMs: 120 } : undefined) } });
    const result = await r.run(['wait_for_presentation_operation', '--before', SELECT_STEP, '--before', HIGHLIGHT_STEP,
      '--timeout-ms', '900']);
    expect(result.stderr).toBe('');
    expect(result.code).toBe(0);
    expect(asked(r).slice(0, 5)).toEqual(['getCapabilities', 'performAction', 'waitForOperation', 'performAction',
      'waitForOperation']);
    expect(callAt(r, 'presentation.waitForOperation', 1).params).toEqual({ operationId: 2, timeoutMs: 900 });
    const document = documentOf(result);
    expect(document.before.map((b) => b.record?.operationId)).toEqual([1, undefined]);
    expect(document.record).toMatchObject({ operationId: 2, status: 'completed' });
  });

  it.each([
    ['fails', { end: FAILED }, { status: 'failed' }],
    ['runs out of time', { end: 'never' }, { status: 'accepted' }],
  ] as const)('a step that %s ends the command before the next', async (_name, script, record) => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? script : undefined) } });
    const result = await r.run(['get_presentation_state', '--timeout-ms', '300', '--hold-ms', '60000', '--before', HIGHLIGHT_STEP,
      '--before', 'clear_all_highlights']);
    expect(result.code).toBe(1);
    expect(asked(r)).toEqual(['getCapabilities', 'performAction', 'waitForOperation', 'resetState', 'waitForOperation']);
    const document = documentOf(result);
    expect(document.before).toHaveLength(1);
    expect(document.before[0]).toMatchObject({ step: HIGHLIGHT_STEP, record });
    expect(document.answer).toBeNull();
    expect(result.stderr).toContain(HIGHLIGHT_STEP);
    expectCleanedUp(r);
  });
});

describe('SC-021 --hold-ms (FR-070)', () => {
  it.each([
    ['an operation', [...HIGHLIGHT], 'presentation.performAction', 250],
    ['a query', ['get_presentation_state', '--before', HIGHLIGHT_STEP], 'presentation.getState', 0],
  ] as const)('the reset after %s is sent no sooner than that after the end', async (_name, args, method, delayMs) => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { delayMs: 250 } : undefined) } });
    expect((await r.run([...args, '--hold-ms', '1500'])).code).toBe(0);
    const held = callAt(r, 'presentation.resetState').ms - (callAt(r, method).ms + delayMs);
    expect(held).toBeGreaterThanOrEqual(1500);
    expect(held).toBeLessThan(1600);
  });
});

describe('SC-021 exit 2: the run configuration (FR-054)', () => {
  it.each([
    ['is missing', null, 'run-configuration.json'],
    ['has no seeds', RUN_CONFIGURATION, 'seeds'],
    ['is invalid', { ...SEEDED, schemaVersion: 2 }, '/schemaVersion'],
  ])('it %s: no host starts', async (_name, runConfiguration, named) => {
    const r = await rig({ runConfiguration });
    for (const args of [HIGHLIGHT, ['get_presentation_state'], ['get_presentation_schema', '--before', HIGHLIGHT_STEP]]) {
      const result = await r.run(args);
      expect(result).toMatchObject({ code: 2, stdout: '' });
      expect(result.stderr).toContain(named);
    }
    expect(r.host.spawns).toHaveLength(0);
  });

  it('an operation without an editor needs none', async () => {
    const r = await rig({ runConfiguration: null });
    expect((await r.run(['get_presentation_schema'])).code).toBe(0);
    expect(r.host.spawns).toHaveLength(1);
  });

  it('an empty list is enough', async () => {
    const r = await rig({ runConfiguration: { ...RUN_CONFIGURATION, seeds: [] } });
    expect((await r.run(HIGHLIGHT)).code).toBe(0);
    expect(r.host.spawns).toHaveLength(1);
    expect(opened.options[0]?.seeds).toEqual([]);
  });

  it('the seeds and the zoom seed reach the session', async () => {
    const r = await rig();
    let seeded: unknown;
    const result = await r.run([...HIGHLIGHT, '--hold-ms', '100'], () => {
      const appData = r.host.spawns[0]?.env.APPDATA;
      if (seeded !== undefined || appData === undefined) return;
      seeded = JSON.parse(fs.readFileSync(path.join(appData, 'Krate Audio', 'Example', 'update.json'), 'utf8'));
    });
    expect(result.code).toBe(0);
    expect(opened.options).toHaveLength(1);
    expect(opened.options[0]).toMatchObject({
      hostExe: r.project.hostExe, modulePath: r.project.module, classId: r.project.snapshot.plugin.classId,
      seeds: SEEDS, zoomSeed: ZOOM_SEED,
    });
    expect((seeded as { checked: number }).checked).toBeGreaterThan(0);
  });
});

describe('SC-021 exit 6: a precondition (FR-056)', () => {
  it('a run in progress', async () => {
    const r = await rig();
    const lockFile = path.join(r.project.dir, 'execution', 'run.lock');
    fs.mkdirSync(path.dirname(lockFile), { recursive: true });
    fs.writeFileSync(lockFile, JSON.stringify({ schemaVersion: 1, runId: '20261225T100000Z-a1b2', pid: process.pid,
      startedAt: '2026-12-25T10:00:00.000Z', commandLine: ['krate-demo', 'run', r.project.dir] }));
    const before = listTree(r.project.dir);
    const result = await r.run(HIGHLIGHT);
    expect(result).toMatchObject({ code: 6, stdout: '' });
    expect(result.stderr.startsWith(`krate-demo presentation: precondition_failed: lock_held: ${lockFile} `)).toBe(true);
    expect(result.stderr).toContain(`pid ${String(process.pid)}`);
    expect(r.host.spawns).toHaveLength(0);
    expect(listTree(r.project.dir)).toEqual(before);
  });

  it('a snapshot that is not current', async () => {
    const r = await rig();
    fs.appendFileSync(r.project.paths.snapshot, '\n');
    const result = await r.run(HIGHLIGHT);
    expect(result).toMatchObject({ code: 6, stdout: '' });
    expect(result.stderr).toContain('E_INPUT_NOT_CURRENT');
    expect(r.host.spawns).toHaveLength(0);
  });

  it('no project, and no host executable', async () => {
    const r = await rig();
    fs.rmSync(r.project.hostExe);
    const noHost = await r.run(['get_presentation_schema']);
    expect(noHost).toMatchObject({ code: 6, stdout: '' });
    expect(noHost.stderr).toContain('krate_demo_host.exe');
    expect(fs.existsSync(sessionDirOf(opened.options[0]))).toBe(false);
    fs.rmSync(path.join(r.project.dir, 'project.json'));
    expect(await r.run(['get_presentation_schema'])).toMatchObject({ code: 6, stdout: '' });
    expect(r.host.spawns).toHaveLength(0);
  });
});

describe('SC-021 exit 4: the host failed (FR-056)', () => {
  /** Exit 4, nothing on stdout, and the kept session directory named on stderr. */
  const expectHostFailure = (r: Rig, result: Result, named: string): void => {
    expect(result).toMatchObject({ code: 4, stdout: '' });
    expect(result.stderr).toContain(named);
    const dir = sessionDirOf(opened.options[0]);
    expect(result.stderr).toContain(dir);
    expect(fs.existsSync(dir)).toBe(true);
    expect(theSession(r).exited).toBe(true);
    expect(r.signals.bound()).toBe(0);
  };

  it('it crashes during the wait', async () => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { end: 'never' } : undefined) } });
    const result = await r.run(HIGHLIGHT, () => {
      const session = r.host.sessions[0];
      if (session?.presentation?.calls.some((c) => c.method === 'presentation.waitForOperation') !== true) return;
      if (!session.exited) session.process.exitWith(3, null);
    });
    expectHostFailure(r, result, 'host_crashed');
  });

  it('it crashes on the way out: the finished document is still printed', async () => {
    const r = await rig();
    const result = await r.run([...HIGHLIGHT, '--hold-ms', '100'], () => {
      const session = r.host.sessions[0];
      session?.core.on('host.shutdown', () => {
        session.process.exitWith(3, null);
        return 'none';
      });
    });
    expect(documentOf(result).record).toMatchObject({ status: 'completed' });
    expectHostFailure(r, { ...result, stdout: '' }, 'crashed');
  });

  it('the transport fails', async () => {
    const r = await rig({ plugin: {
      script: (c) => (c.method === 'presentation.performAction' ? { transportFails: true } : undefined),
    } });
    expectHostFailure(r, await r.run(HIGHLIGHT), 'presentation_transport_failed');
  });

  it('it does not open the editor', async () => {
    const r = await rig({ host: { editorOpenError: true } });
    expectHostFailure(r, await r.run(HIGHLIGHT), 'editor_unavailable');
  });

  it('it is older than the Presentation API', async () => {
    const r = await rig({ host: { rung: 1 } });
    expectHostFailure(r, await r.run(['get_presentation_capabilities']), 'demo host 0.0.0');
  });
});

describe('SC-021 exit 5: interrupted (FR-056)', () => {
  it.each([
    ['the wait', 'SIGINT', HIGHLIGHT, 'never'],
    ['the hold', 'SIGBREAK', [...HIGHLIGHT, '--hold-ms', '60000'], 'completed'],
  ] as const)('during %s, by %s: the host is asked to stop', async (_name, signal, args, end) => {
    const r = await rig({ plugin: { script: (c) => (c.method === 'presentation.performAction' ? { end } : undefined) } });
    let raisedAt = -1;
    let waitedAt = -1;
    const result = await r.run(args, () => {
      const waited = r.host.sessions[0]?.presentation?.calls.some((c) => c.method === 'presentation.waitForOperation');
      if (waited === true && waitedAt < 0) waitedAt = systemClock.now();
      if (raisedAt >= 0 || waitedAt < 0 || systemClock.now() - waitedAt < 100) return;
      raisedAt = systemClock.now();
      r.signals.raise(signal);
    });
    expect(result).toMatchObject({ code: 5, stdout: '' });
    expect(raisedAt).toBeGreaterThanOrEqual(0);
    expect(systemClock.now() - raisedAt).toBeLessThan(1000);
    expect(asked(r)).not.toContain('resetState');
    expect(theSession(r).received.at(-1)?.method).toBe('host.shutdown');
    // No timer of the command holds the process open.
    expect(vi.getTimerCount()).toBe(0);
    expectCleanedUp(r);
  });
});
