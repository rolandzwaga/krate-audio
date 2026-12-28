// Opt-in, lane W5 only: the real demo host with Profundum's editor on the desktop (specs/krate-demo-phase5/tasks.md T042;
// plan.md section 7.4 row `host-window.test.ts`; spec.md SC-021 zoom steps, SC-025 (2), SC-049 preset-folder half).
// Collected only by vitest.host.config.ts and run by specs/krate-demo-phase5/evidence/lane-w5-window.mjs with
// KRATE_DEMO_WINDOW_LANE=1; never a gate (it opens a real window and loads a product plugin from the phase tree).
//
// Settings (DS8, plan section 6): APPDATA and USERPROFILE of the host are the session's marked directory, so
// Platform::getAppSettingsDirectory("Profundum") is `<session>/Krate Audio/Profundum`
// (plugins/shared/src/platform/preset_paths.cpp:53-58, plugins/profundum/src/version.h:35) and the user-preset folder is
// `<session>/Documents/Krate Audio/Profundum` (preset_paths.cpp:12-14). `update_state.json` carries `last_check_epoch`
// (plugins/shared/src/update/update_checker.cpp:265-267, file name :310), set to the session start by the adapter
// (`sessionStartKeys`), so the editor's update check finds its cooldown running. `ui_state.json` carries `zoom_percent`
// (plugins/shared/src/ui/editor_zoom_store.cpp:20-21, read :66-73 as the nearest of the five steps of
// plugins/shared/src/ui/editor_zoom.h:28). Profundum's editor is 960 x 600 at zoom 100
// (plugins/profundum/resources/editor.uidesc:133).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { PassThrough, type Readable, type Writable } from 'node:stream';
import { setTimeout as sleep } from 'node:timers/promises';
import { describe, expect, it } from 'vitest';

import { openHostSession, type HostAdapter } from '../../src/host/index.ts';
import { spawnHost, type HostLauncher, type HostProcessLike } from '../../src/host/launcher.ts';
import { validateIncoming } from '../../src/host/schemas.ts';
import type { HostOutcome, HostSessionOptions, SeedFile, ZoomSeedDescriptor } from '../../src/host/types.ts';
import { createHostPresentationAdapter } from '../../src/presentation/index.ts';
import { listTree, type ListingEntry } from '../helpers/listing.ts';
import { requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const ENV = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_PROFUNDUM_VST3', 'KRATE_DEMO_WINDOW_LANE']);
if (ENV.KRATE_DEMO_WINDOW_LANE !== '1') {
  throw new Error('host-window.test.ts runs only in lane W5: KRATE_DEMO_WINDOW_LANE must be 1 (plan section 7.4)');
}
const HOST_EXE = ENV.KRATE_DEMO_HOST_EXE ?? '';
const PROFUNDUM_VST3 = ENV.KRATE_DEMO_PROFUNDUM_VST3 ?? '';

const SETTINGS_REL = 'Krate Audio/Profundum';
const PRESET_FOLDER_REL = 'Documents/Krate Audio/Profundum';

/** Profundum's zoom seed descriptor, as test data (tasks.md T042; editor_zoom.h:28, editor_zoom_store.cpp:20-21). */
const ZOOM_SEED: ZoomSeedDescriptor = {
  relativePath: `${SETTINGS_REL}/ui_state.json`,
  key: 'zoom_percent',
  steps: [1, 1.25, 1.5, 1.75, 2],
};

const UPDATE_STATE_SEED: SeedFile = {
  relativePath: `${SETTINGS_REL}/update_state.json`,
  content: `${JSON.stringify({ last_check_epoch: 0 })}\n`,
  sessionStartKeys: ['last_check_epoch'],
};

const UI_STATE_SEED: SeedFile = {
  relativePath: ZOOM_SEED.relativePath,
  content: `${JSON.stringify({ zoom_percent: 100 })}\n`,
};

/** SC-021: `window.info` at each of the five zoom steps, content scale 1. */
const ZOOM_STEP_SIZES: readonly { readonly width: number; readonly height: number }[] = [
  { width: 960, height: 600 },
  { width: 1200, height: 750 },
  { width: 1440, height: 900 },
  { width: 1680, height: 1050 },
  { width: 1920, height: 1200 },
];

function sha256(text: string | Buffer): string {
  return createHash('sha256').update(text).digest('hex');
}

/** The real `%APPDATA%\Krate Audio` (SC-027's listing), or `null` when it does not exist. Read only. */
function realAppDataListing(): ListingEntry[] | null {
  const appData = process.env.APPDATA;
  if (appData === undefined || appData === '') throw new Error('APPDATA is not set in the test process');
  const root = path.join(appData, 'Krate Audio');
  return fs.existsSync(root) ? listTree(root) : null;
}

function sessionOptions(workRoot: string, seeds: readonly SeedFile[], launcher?: HostLauncher): HostSessionOptions {
  const recordDir = path.join(workRoot, 'record');
  const workDir = path.join(workRoot, 'work');
  fs.mkdirSync(recordDir, { recursive: true });
  fs.mkdirSync(workDir, { recursive: true });
  return {
    hostExe: HOST_EXE,
    modulePath: PROFUNDUM_VST3,
    parameterMap: { entries: [] },
    presetMap: { entries: [] },
    seeds,
    zoomSeed: ZOOM_SEED,
    recordDir,
    workDir,
    ...(launcher === undefined ? {} : { launcher }),
  };
}

/** Runs `body` on an open session; a failure aborts the host so no window or process outlives the case. */
async function withSession(options: HostSessionOptions, body: (host: HostAdapter) => Promise<HostOutcome>): Promise<HostOutcome> {
  const host = await openHostSession(options);
  let ended = false;
  try {
    const outcome = await body(host);
    ended = true;
    return outcome;
  } finally {
    if (!ended) await host.abort('host-window.test.ts: case failed').catch(() => undefined);
  }
}

// ---- SC-025 (2): every byte the host wrote, taken between the real pipes and the adapter ----

interface PipeTap {
  spawns: number;
  readonly stdin: Buffer[];
  readonly stdout: Buffer[];
  readonly stderr: Buffer[];
  /** Resolves when the host's stdout and stderr have both ended. */
  ended: Promise<void>;
}

/** Copies `from` into `to` and `sink`; resolves when `from` ends or closes. */
function forward(from: Readable, to: PassThrough, sink: Buffer[]): Promise<void> {
  return new Promise((resolve) => {
    from.on('data', (chunk: Buffer) => {
      sink.push(chunk);
      to.write(chunk);
    });
    const finish = (): void => {
      if (!to.writableEnded) to.end();
      resolve();
    };
    from.once('end', finish);
    from.once('close', finish);
    from.once('error', (error: Error) => {
      to.destroy(error);
      resolve();
    });
  });
}

/** The real host process seen through PassThrough pipes, so the adapter reads exactly what the host wrote. */
class TappedHostProcess implements HostProcessLike {
  readonly stdin: Writable;
  readonly stdout: Readable;
  readonly stderr: Readable;
  readonly #child: HostProcessLike;

  constructor(child: HostProcessLike, tap: PipeTap) {
    this.#child = child;
    const stdout = new PassThrough();
    const stderr = new PassThrough();
    const stdin = new PassThrough();
    tap.ended = Promise.all([forward(child.stdout, stdout, tap.stdout), forward(child.stderr, stderr, tap.stderr)]).then(
      () => undefined,
    );
    stdin.on('data', (chunk: Buffer) => {
      tap.stdin.push(chunk);
      child.stdin.write(chunk);
    });
    stdin.once('end', () => {
      child.stdin.end();
    });
    child.stdin.on('error', (error: Error) => {
      stdin.destroy(error);
    });
    this.stdin = stdin;
    this.stdout = stdout;
    this.stderr = stderr;
  }

  get pid(): number | undefined {
    return this.#child.pid;
  }

  kill(): boolean {
    return this.#child.kill();
  }

  once(event: 'exit', l: (code: number | null, signal: NodeJS.Signals | null) => void): this {
    this.#child.once(event, l);
    return this;
  }
}

function tappingLauncher(tap: PipeTap): HostLauncher {
  return (exe, args, env) => {
    tap.spawns += 1;
    return new TappedHostProcess(spawnHost(exe, args, env), tap);
  };
}

interface Line { readonly text: string; readonly bytes: number }

/** Lines with their byte counts (terminator included); `trailing` is the byte count after the last `\n`. */
function splitLines(bytes: Buffer): { readonly lines: readonly Line[]; readonly trailing: number } {
  const lines: Line[] = [];
  let start = 0;
  for (let i = bytes.indexOf(0x0a); i !== -1; i = bytes.indexOf(0x0a, start)) {
    lines.push({ text: bytes.subarray(start, i + 1).toString('utf8'), bytes: i + 1 - start });
    start = i + 1;
  }
  return { lines, trailing: bytes.length - start };
}

function parseJson(text: string): unknown {
  try {
    return JSON.parse(text) as unknown;
  } catch {
    return undefined;
  }
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** Request id to method, from the adapter's stdin lines. */
function requestMethods(stdin: Buffer): Map<unknown, string> {
  const methods = new Map<unknown, string>();
  for (const line of splitLines(stdin).lines) {
    const msg = parseJson(line.text);
    if (isRecord(msg) && typeof msg.method === 'string' && 'id' in msg) methods.set(msg.id, msg.method);
  }
  return methods;
}

interface StdoutAudit {
  readonly readySeen: boolean;
  readonly validLines: number;
  readonly nonProtocolBytes: number;
  readonly failures: readonly string[];
}

/** SC-025: every stdout byte after `host.ready` belongs to a line that validates (`validateIncoming`). */
function auditStdout(stdout: Buffer, methods: Map<unknown, string>): StdoutAudit {
  const { lines, trailing } = splitLines(stdout);
  let readySeen = false;
  let validLines = 0;
  let nonProtocolBytes = 0;
  const failures: string[] = [];
  for (const [index, line] of lines.entries()) {
    const msg = parseJson(line.text);
    if (!readySeen) {
      readySeen = isRecord(msg) && msg.method === 'host.ready';
      continue;
    }
    if (msg === undefined) {
      nonProtocolBytes += line.bytes;
      failures.push(`line ${String(index + 1)}: not JSON: ${line.text.slice(0, 120)}`);
      continue;
    }
    const isResponse = isRecord(msg) && !('method' in msg) && 'id' in msg;
    const check = validateIncoming(msg, isResponse ? methods.get(msg.id) : undefined);
    if (check.ok) {
      validLines += 1;
    } else {
      nonProtocolBytes += line.bytes;
      failures.push(`line ${String(index + 1)}: ${check.path} ${check.message}`);
    }
  }
  if (readySeen && trailing > 0) {
    nonProtocolBytes += trailing;
    failures.push(`${String(trailing)} bytes after the last line terminator`);
  }
  return { readySeen, validLines, nonProtocolBytes, failures };
}

// ---- the cases ----

describe('host-window: the real host with Profundum\'s editor (lane W5)', () => {
  const tmp = useRealHostTempDir();

  it('SC-021: setZoomStep opens the editor at each of the five steps; the real %APPDATA%\\Krate Audio is unchanged', async () => {
    const appDataBefore = realAppDataListing();
    let sessionDir = '';

    const outcome = await withSession(sessionOptions(tmp.path, [UPDATE_STATE_SEED, UI_STATE_SEED]), async (host) => {
      sessionDir = host.presentation.sessionDir;
      const presentation = createHostPresentationAdapter(host, ZOOM_SEED);

      const opened = await presentation.openEditor('Profundum');
      expect(opened).toEqual({ width: 960, height: 600, contentScale: 1 });

      for (const [step, size] of ZOOM_STEP_SIZES.entries()) {
        const info = await presentation.setZoomStep(step);
        expect(info.open, `step ${String(step)} open`).toBe(true);
        expect({ width: info.width, height: info.height, contentScale: info.contentScale }, `step ${String(step)}`).toEqual({
          ...size,
          contentScale: 1,
        });
        const seed = JSON.parse(fs.readFileSync(path.join(sessionDir, ...ZOOM_SEED.relativePath.split('/')), 'utf8')) as unknown;
        expect(isRecord(seed) ? seed[ZOOM_SEED.key] : undefined, `step ${String(step)} seed`).toBe(
          Math.round((ZOOM_SEED.steps[step] ?? 0) * 100),
        );
      }

      await presentation.closeEditor();
      return host.shutdown();
    });

    expect(outcome.outcome).toBe('stopped');
    expect(outcome.record.ok).toBe(true);
    expect(sessionDir).not.toBe('');
    expect(fs.existsSync(sessionDir), 'the session directory is removed after the host exits').toBe(false);
    expect(realAppDataListing()).toEqual(appDataBefore);
  });

  it('SC-025 (2) and SC-049: editor open for the whole session, clean stdout and stderr, the seeded preset folder untouched', async () => {
    const appDataBefore = realAppDataListing();
    const presetName = 'W5 Seed.vstpreset';
    const presetContent = 'krate-demo lane W5 seed preset (SC-049): never opened, never rewritten\n';
    const presetSeed: SeedFile = { relativePath: `${PRESET_FOLDER_REL}/${presetName}`, content: presetContent };
    const tap: PipeTap = { spawns: 0, stdin: [], stdout: [], stderr: [], ended: Promise.resolve() };
    let sessionDir = '';
    let presetFolderAfterRun: ListingEntry[] = [];

    const options = sessionOptions(tmp.path, [UPDATE_STATE_SEED, UI_STATE_SEED, presetSeed], tappingLauncher(tap));
    const outcome = await withSession(options, async (host) => {
      sessionDir = host.presentation.sessionDir;
      const presentation = createHostPresentationAdapter(host, ZOOM_SEED);
      expect(await presentation.openEditor('Profundum')).toEqual({ width: 960, height: 600, contentScale: 1 });

      // A short real-time run with the editor open, so stdout carries the processing traffic too.
      await host.configure({ pacing: 'realtime' });
      await host.start(path.join(tmp.path, 'w5-run.wav'));
      await sleep(1000);
      await host.stop();
      expect((await presentation.editorSize()).open, 'the editor is still open after the run').toBe(true);

      // No preset browser was opened: the user-preset folder holds the seeded file and nothing else.
      presetFolderAfterRun = listTree(path.join(sessionDir, ...PRESET_FOLDER_REL.split('/')));
      return host.shutdown();
    });
    await tap.ended;

    expect(outcome.outcome).toBe('stopped');
    expect(outcome.record.ok).toBe(true);
    expect(tap.spawns).toBe(1);

    // SC-025 (2).
    const audit = auditStdout(Buffer.concat(tap.stdout), requestMethods(Buffer.concat(tap.stdin)));
    expect(audit.readySeen, 'host.ready on stdout').toBe(true);
    expect(audit.validLines, 'protocol lines after host.ready').toBeGreaterThan(0);
    expect(audit.failures).toEqual([]);
    expect(audit.nonProtocolBytes).toBe(0);
    expect(Buffer.concat(tap.stderr).length, `stderr: ${Buffer.concat(tap.stderr).toString('utf8').slice(0, 400)}`).toBe(0);

    // SC-049, the preset-folder half.
    const presetSha = sha256(presetContent);
    expect(presetFolderAfterRun.map((e) => ({ path: e.path, kind: e.kind, sha256: e.sha256 }))).toEqual([
      { path: presetName, kind: 'file', sha256: presetSha },
    ]);
    const presetRecord = outcome.record.seeds.find((s) => s.relativePath === presetSeed.relativePath);
    expect(presetRecord).toEqual({ relativePath: presetSeed.relativePath, sha256Before: presetSha, sha256After: presetSha });
    expect(fs.existsSync(sessionDir), 'the session directory is removed after the host exits').toBe(false);
    expect(realAppDataListing()).toEqual(appDataBefore);
  });
});
