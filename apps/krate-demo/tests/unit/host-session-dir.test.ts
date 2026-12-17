// The session's marked settings directory and one host per session (specs/krate-demo-phase5/spec.md DS8, FR-100,
// FR-108, FR-109, SC-028 vitest half, SC-040, SC-049 vitest half; plan.md PD16, section 3.21 `session-dir.ts` and
// `adapter.ts`, section 7.3 row "SC-028 TS, 040, 049 TS, FR-109"; tasks.md T038).
//
// `os.tmpdir()` reads TEMP on every call (Node lib/os.js `tmpdir()`), so each case points TEMP and TMP at its own
// temporary directory: every session directory lands there, the "nothing written" listings see only this case's
// writes, and the directory is removed after the case whatever the code under test did.
//
// Expected red: the createSessionDir / checkSeedPath / marker cases until T063 (session-dir.ts) and T062 (errors.ts,
// schemas.ts); the openHostSession cases until G6 (T078 adapter, T036 fake host).

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject } from 'ajv/dist/2020.js';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/adapter.ts';
import { HostAdapterError } from '../../src/host/errors.ts';
import type { HostErrorName } from '../../src/host/errors.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { HostLauncher } from '../../src/host/launcher.ts';
import { checkSeedPath, createSessionDir } from '../../src/host/session-dir.ts';
import type { SeedFile, VstParamId } from '../../src/host/types.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import type { createFakeHostProcess } from '../helpers/fake-host-process.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const MARKER_NAME = '.krate-demo-session';
const SESSION_PREFIX = 'krate-demo-session-';
const CONTRACTS = fileURLToPath(new URL('../../contracts/', import.meta.url));

function readJson(file: string): unknown {
  return JSON.parse(fs.readFileSync(file, 'utf8')) as unknown;
}

/** The marker contract, Ajv2020 strict over the real schema file (plan section 4, PD16). */
const validateMarker = new Ajv2020({ strict: true, allErrors: true }).compile(
  readJson(path.join(CONTRACTS, 'host-session', 'session-marker.schema.json')) as AnySchemaObject,
);

/** The fixture-shaped dump of the contract's own valid `plugin.listParameters` response (IDs 0 and 1 among them). */
const FIXTURE_DUMP = (
  readJson(path.join(CONTRACTS, 'host-protocol', 'fixtures', 'valid', 'plugin-listParameters', 'response.json')) as {
    readonly result: { readonly parameters: readonly unknown[] };
  }
).result.parameters;

/** Every key of `env` whose name is `name` without regard to letter case (Windows environment names). */
function keysNamed(env: NodeJS.ProcessEnv, name: string): string[] {
  return Object.keys(env).filter((k) => k.toUpperCase() === name.toUpperCase());
}

/** The single value of `name` in a spawn env: two keys differing only in case would make the child's value a guess. */
function soleValue(env: NodeJS.ProcessEnv, name: string): string | undefined {
  const keys = keysNamed(env, name);
  expect(keys, `exactly one ${name} key in the spawn env`).toHaveLength(1);
  const [key] = keys;
  return key === undefined ? undefined : env[key];
}

function expectAdapterError(error: unknown, name: HostErrorName): void {
  expect(error).toBeInstanceOf(HostAdapterError);
  expect((error as HostAdapterError).name_).toBe(name);
}

/** Runs `run`, which must throw `SeedPathRefused`. */
function expectSeedRefused(run: () => unknown): void {
  let caught: unknown = undefined;
  try {
    run();
  } catch (error: unknown) {
    caught = error;
  }
  expectAdapterError(caught, 'SeedPathRefused');
}

/** The directory's real parent, lower-cased (TEMP is this case's directory, already a real path). */
function parentOf(dir: string): string {
  return fs.realpathSync.native(path.dirname(dir)).toLowerCase();
}

function useStubbedTemp(): ReturnType<typeof useTempDir> {
  const temp = useTempDir('krate-demo-p5-sdir-');
  beforeEach(() => {
    vi.stubEnv('TEMP', temp.path);
    vi.stubEnv('TMP', temp.path);
  });
  afterEach(() => {
    vi.unstubAllEnvs();
  });
  return temp;
}

const REFUSED_SEED_PATHS = [
  '..\\x', // SC-040
  'C:\\x', // SC-040
  '\\\\server\\share\\x', // SC-040
  'a\\..\\..\\x', // SC-040
  '../x',
  'a/../../x',
  '//server/share/x',
  '\\x', // root-relative
  '/x', // root-relative
  'C:x', // drive-relative
  'a\\..\\b.json', // a `..` segment is refused even when it stays inside (plan section 3.21)
] as const;

describe('checkSeedPath and createSessionDir refuse a seed that leaves the directory (SC-040, FR-108)', () => {
  const temp = useStubbedTemp();

  it.each(REFUSED_SEED_PATHS)('checkSeedPath(%j) throws SeedPathRefused', (relative) => {
    expectSeedRefused(() => {
      checkSeedPath(relative);
    });
  });

  it.each(REFUSED_SEED_PATHS)('createSessionDir with a seed at %j writes nothing, no session directory either', (relative) => {
    expect(os.tmpdir()).toBe(temp.path);
    const before = listTree(temp.path);

    expectSeedRefused(() => createSessionDir([{ relativePath: relative, content: '{"k":1}' }], Date.now()));

    expect(listTree(temp.path)).toEqual(before);
  });

  it('checks every seed before writing any: a valid seed listed before a refused one is not written', () => {
    const before = listTree(temp.path);

    expectSeedRefused(() =>
      createSessionDir(
        [
          { relativePath: 'a\\b.json', content: '{"k":1}' },
          { relativePath: '..\\x', content: '{"k":2}' },
        ],
        Date.now(),
      ),
    );

    expect(listTree(temp.path)).toEqual(before);
  });

  it('accepts a\\b.json and b.json', () => {
    expect(() => {
      checkSeedPath('a\\b.json');
    }).not.toThrow();
    expect(() => {
      checkSeedPath('b.json');
    }).not.toThrow();
  });
});

describe('createSessionDir writes the marked directory and its seeds (PD16, DS8, FR-108)', () => {
  const temp = useStubbedTemp();

  it('creates krate-demo-session-* directly under os.tmpdir() and writes a\\b.json inside it, content unchanged', () => {
    const content = '{ "k": 1, "text": "seed" }\n';
    const session = createSessionDir([{ relativePath: 'a\\b.json', content }], Date.now());

    expect(path.basename(session.dir).startsWith(SESSION_PREFIX)).toBe(true);
    expect(parentOf(session.dir)).toBe(temp.path.toLowerCase());
    expect(fs.statSync(session.dir).isDirectory()).toBe(true);
    expect(fs.readFileSync(path.join(session.dir, 'a', 'b.json'), 'utf8')).toBe(content);

    const written = listTree(temp.path).map((e) => e.path.slice(path.basename(session.dir).length));
    expect(written.sort(), 'only the directory, its marker and the seed').toEqual(
      ['', `/${MARKER_NAME}`, '/a', '/a/b.json'].sort(),
    );
  });

  it('writes a .krate-demo-session marker that validates against session-marker.schema.json', () => {
    const now = Date.now();
    const session = createSessionDir([], now);

    const marker = readJson(path.join(session.dir, MARKER_NAME));
    const valid = validateMarker(marker);
    expect(validateMarker.errors ?? [], 'Ajv errors').toEqual([]);
    expect(valid).toBe(true);
    expect(marker).toEqual({
      schemaVersion: 1,
      createdEpochSeconds: session.sessionStartEpochSeconds,
      adapterPid: process.pid,
    });
    expect(Math.abs(session.sessionStartEpochSeconds - now / 1000)).toBeLessThan(1);
  });
});

describe('a seed field marked as the session start time is computed at run time (SC-028 vitest half, DS8, FR-108)', () => {
  useStubbedTemp();

  afterEach(() => {
    vi.useRealTimers();
  });

  /** The caller's own value for the marked key is a placeholder the adapter must replace, never an epoch. */
  const seed: SeedFile = {
    relativePath: 'update_state.json',
    content: JSON.stringify({ last_check_epoch: 0, keep: 'kept as given' }),
    sessionStartKeys: ['last_check_epoch'],
  };

  function readSeed(dir: string): { readonly last_check_epoch: unknown; readonly keep: unknown } {
    return readJson(path.join(dir, 'update_state.json')) as { readonly last_check_epoch: unknown; readonly keep: unknown };
  }

  it('two sessions created 2 s apart on fake timers write epochs exactly 2 apart, never the caller value', () => {
    const start = Date.now();
    vi.useFakeTimers({ toFake: ['Date'] });
    vi.setSystemTime(start);

    const first = createSessionDir([seed], Date.now());
    vi.advanceTimersByTime(2000);
    const second = createSessionDir([seed], Date.now());

    expect(first.dir).not.toBe(second.dir);
    expect(second.sessionStartEpochSeconds - first.sessionStartEpochSeconds).toBe(2);

    const a = readSeed(first.dir);
    const b = readSeed(second.dir);
    expect(a.last_check_epoch).toBe(first.sessionStartEpochSeconds);
    expect(b.last_check_epoch).toBe(second.sessionStartEpochSeconds);
    expect(Number(b.last_check_epoch) - Number(a.last_check_epoch)).toBe(2);
    expect(Math.abs(first.sessionStartEpochSeconds - start / 1000)).toBeLessThan(1);
    expect(a.keep, 'an unmarked key keeps the caller value').toBe('kept as given');
    expect(b.keep).toBe('kept as given');
  });

  it('a caller value that looks like a plausible epoch is replaced too', () => {
    const now = Date.now();
    const plausible = Math.floor(now / 1000) - 86_400; // computed here, a day before this run
    const session = createSessionDir(
      [{ ...seed, content: JSON.stringify({ last_check_epoch: plausible, keep: 'kept as given' }) }],
      now,
    );

    expect(readSeed(session.dir).last_check_epoch).toBe(session.sessionStartEpochSeconds);
    expect(session.sessionStartEpochSeconds).not.toBe(plausible);
  });
});

type FakeProcess = ReturnType<typeof createFakeHostProcess>;

interface Spawned {
  readonly markerAtSpawn: boolean;
  readonly seedAtSpawn: boolean;
}

interface Harness {
  readonly launcher: HostLauncher;
  readonly spawns: ReturnType<typeof fakeLauncher>['spawns'];
  readonly processes: FakeProcess[];
  readonly cores: FakeHostCore[];
  readonly seen: Spawned[];
}

const SEED_PATH = 'a\\b.json';

/**
 * The fake launcher (tests/helpers/fake-host-process.ts), each fake host answering every method by default and exiting
 * 0 after it replies to `host.shutdown`, as the real host does. A `kill()` that leaves the fake without an exit is
 * completed with one, as a killed child process would; at each spawn it records whether the marker and the seed exist.
 */
function makeHarness(): Harness {
  const cores: FakeHostCore[] = [];
  const processes: FakeProcess[] = [];
  const seen: Spawned[] = [];
  const fake = fakeLauncher(() => {
    const core = new FakeHostCore({ dump: FIXTURE_DUMP });
    const index = cores.length;
    core.on('host.shutdown', () => {
      setTimeout(() => {
        processes[index]?.exitWith(0, null);
      }, 0);
      return 'auto';
    });
    cores.push(core);
    return core;
  });
  const launcher: HostLauncher = (exe, args, env) => {
    // No assertion here (the adapter would see it as a launcher failure): the cases assert the env from `spawns`.
    const [appDataKey] = keysNamed(env, 'APPDATA');
    const appData = (appDataKey === undefined ? undefined : env[appDataKey]) ?? '';
    seen.push({
      markerAtSpawn: fs.existsSync(path.join(appData, MARKER_NAME)),
      seedAtSpawn: fs.existsSync(path.join(appData, 'a', 'b.json')),
    });
    fake.launcher(exe, args, env);
    const proc = fake.last();
    let exited = false;
    proc.once('exit', () => {
      exited = true;
    });
    const kill = proc.kill.bind(proc);
    proc.kill = () => {
      const sent = kill();
      if (!exited) proc.exitWith(null, 'SIGTERM');
      return sent;
    };
    processes.push(proc);
    return proc;
  };
  return { launcher, spawns: fake.spawns, processes, cores, seen };
}

describe('openHostSession: one marked directory and one host per session (SC-049 vitest half, SC-040, FR-100, FR-109)', () => {
  const temp = useStubbedTemp();
  let opened: HostAdapter[] = [];
  let harnesses: Harness[] = [];

  beforeEach(() => {
    opened = [];
    harnesses = [];
  });

  afterEach(async () => {
    await Promise.allSettled(opened.map((session) => session.abort('test cleanup')));
    for (const h of harnesses) for (const core of h.cores) core.stopHeartbeats();
  });

  function harness(): Harness {
    const h = makeHarness();
    harnesses.push(h);
    return h;
  }

  async function open(h: Harness): Promise<HostAdapter> {
    const root = temp.path;
    const modulePath = path.join(root, 'build', 'Fake.vst3');
    const hostExe = path.join(root, 'bin', 'krate_demo_host.exe');
    fs.mkdirSync(modulePath, { recursive: true });
    fs.mkdirSync(path.dirname(hostExe), { recursive: true });
    if (!fs.existsSync(hostExe)) fs.writeFileSync(hostExe, 'not a real executable: the fake launcher never runs it');
    const n = String(opened.length);
    const recordDir = path.join(root, `record-${n}`);
    const workDir = path.join(root, `work-${n}`);
    fs.mkdirSync(recordDir);
    fs.mkdirSync(workDir);
    const session = await openHostSession({
      hostExe,
      modulePath,
      parameterMap: {
        entries: [
          { semanticId: 'gain', vstId: 0 as VstParamId },
          { semanticId: 'bypass', vstId: 1 as VstParamId },
        ],
      },
      presetMap: { entries: [{ presetId: 'init', path: path.join(root, 'init.vstpreset') }] },
      seeds: [{ relativePath: SEED_PATH, content: '{"k":1}' }],
      recordDir,
      workDir,
      launcher: h.launcher,
    });
    opened.push(session);
    return session;
  }

  function sessionDirOf(h: Harness, spawnIndex: number): string {
    const spawn = h.spawns[spawnIndex];
    expect(spawn, `spawn ${String(spawnIndex)}`).toBeDefined();
    const dir = spawn === undefined ? undefined : soleValue(spawn.env, 'APPDATA');
    expect(dir).toBeDefined();
    return dir ?? '';
  }

  it('spawns with APPDATA and USERPROFILE both the marked directory and PROGRAMDATA the orchestrator\'s own', async () => {
    const h = harness();
    await open(h);

    expect(h.spawns).toHaveLength(1);
    const env = h.spawns[0]?.env ?? {};
    const dir = sessionDirOf(h, 0);
    expect(soleValue(env, 'USERPROFILE')).toBe(dir);
    expect(dir).not.toBe(process.env.APPDATA);
    expect(dir).not.toBe(process.env.USERPROFILE);
    expect(process.env.PROGRAMDATA, 'this test runs on Windows').toBeDefined();
    expect(soleValue(env, 'PROGRAMDATA')).toBe(process.env.PROGRAMDATA);

    expect(path.basename(dir).startsWith(SESSION_PREFIX)).toBe(true);
    expect(parentOf(dir)).toBe(temp.path.toLowerCase());
    expect(h.seen[0]?.markerAtSpawn, 'the marker exists before the host starts').toBe(true);
    expect(h.seen[0]?.seedAtSpawn, 'the seed is written before the host starts').toBe(true);

    const marker = readJson(path.join(dir, MARKER_NAME));
    expect(validateMarker(marker)).toBe(true);
    expect(marker).toMatchObject({ schemaVersion: 1, adapterPid: process.pid });
  });

  it('two sessions get two directories and one spawn each', async () => {
    const h = harness();
    await open(h);
    expect(h.spawns).toHaveLength(1);
    await open(h);
    expect(h.spawns).toHaveLength(2);

    const first = sessionDirOf(h, 0);
    const second = sessionDirOf(h, 1);
    expect(first.toLowerCase()).not.toBe(second.toLowerCase());
    expect(fs.existsSync(path.join(first, MARKER_NAME))).toBe(true);
    expect(fs.existsSync(path.join(second, MARKER_NAME))).toBe(true);
  });

  type End = 'crash' | 'kill' | 'shutdown';
  const ENDS: readonly { readonly end: End; readonly error: HostErrorName | undefined }[] = [
    { end: 'crash', error: 'host_crashed' },
    { end: 'kill', error: 'host_aborted' },
    { end: 'shutdown', error: undefined },
  ];

  async function endSession(h: Harness, session: HostAdapter, end: End): Promise<void> {
    if (end === 'crash') {
      const proc = h.processes[0];
      expect(proc).toBeDefined();
      proc?.exitWith(3235774465, null); // 0xC0000005, an access violation
    } else if (end === 'kill') {
      await session.abort('test');
    } else {
      await session.shutdown();
    }
  }

  function everyCall(session: HostAdapter): readonly (readonly [string, () => Promise<unknown>])[] {
    const zero = { base64: '', sha256: '0'.repeat(64), bytes: 0 };
    return [
      ['setParameter', () => session.setParameter('gain', 0.5)],
      ['getParameter', () => session.getParameter('gain')],
      ['loadPreset', () => session.loadPreset('init')],
      ['resetToKnownState', () => session.resetToKnownState()],
      ['configure', () => session.configure({})],
      ['start', () => session.start(path.join(temp.path, 'after-end.wav'))],
      ['stop', () => session.stop()],
      ['stats', () => session.stats()],
      [
        'uploadSchedule',
        () => session.uploadSchedule([{ kind: 'immediate', parameter: 'gain', value: 0.5, atMs: 0 }], { atSample: 0 }),
      ],
      ['clearSchedule', () => session.clearSchedule()],
      ['panic', () => session.panic()],
      ['captureState', () => session.captureState()],
      ['applyState', () => session.applyState({ component: zero, controller: zero })],
      ['listParameters', () => session.listParameters()],
      ['capabilities', () => session.capabilities()],
      ['presentation.openEditor', () => session.presentation.openEditor('after end')],
      ['presentation.closeEditor', () => session.presentation.closeEditor()],
      ['presentation.focus', () => session.presentation.focus()],
      ['presentation.setContentScale', () => session.presentation.setContentScale(1)],
      ['presentation.setSize', () => session.presentation.setSize(640, 480)],
      ['presentation.info', () => session.presentation.info()],
    ];
  }

  it.each(ENDS)('after a $end the directory is gone, every call rejects, nothing is sent and nothing respawns', async ({ end, error }) => {
    const h = harness();
    const session = await open(h);
    expect(h.spawns).toHaveLength(1);
    const dir = sessionDirOf(h, 0);
    expect(fs.existsSync(dir)).toBe(true);

    await endSession(h, session, end);

    await vi.waitFor(() => {
      expect(fs.existsSync(dir), 'the session directory is removed after the host exits').toBe(false);
    });
    const sentBefore = h.cores[0]?.received.length;

    for (const [name, call] of everyCall(session)) {
      let caught: unknown = undefined;
      let resolved = false;
      try {
        await call();
        resolved = true;
      } catch (e: unknown) {
        caught = e;
      }
      expect(resolved, `${name} after the ${end} resolves`).toBe(false);
      expect(caught, `${name} after the ${end}`).toBeInstanceOf(HostAdapterError);
      if (error !== undefined) expectAdapterError(caught, error);
    }
    await Promise.allSettled([session.shutdown(), session.abort('again')]);

    expect(h.spawns, 'one host per session, never a respawn').toHaveLength(1);
    expect(h.cores, 'one fake host per session').toHaveLength(1);
    expect(h.cores[0]?.received.length, 'no message reaches the ended host').toBe(sentBefore);
  });
});
