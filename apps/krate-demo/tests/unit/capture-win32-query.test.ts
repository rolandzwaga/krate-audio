// win32-query.ts over a fake ToolRunner (specs/krate-demo-phase9/plan.md section 3.6 and PD10; tasks.md T017; FR-016,
// FR-023, FR-025, FR-026, SC-020's state mapping, SC-023). The fake answers with the JSON the embedded scripts print;
// the real scripts are compiled and run only by the opt-in capture-win32.test.ts (T036).

import { describe, expect, it } from 'vitest';

import type { ToolResult, ToolRunner } from '../../src/capture/seams.ts';
import {
  listOutputs,
  measureWindow,
  measurementForLog,
  notificationState,
  primaryOutputIndex,
} from '../../src/capture/win32-query.ts';
import type { WindowMeasurement } from '../../src/capture/win32-query.ts';

interface Call {
  readonly exe: string;
  readonly args: readonly string[];
  readonly env: NodeJS.ProcessEnv;
  readonly timeoutMs: number;
  /** The decoded `-EncodedCommand` script. */
  readonly script: string;
}

const PREFIX = ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-EncodedCommand'];

function decode(args: readonly string[]): string {
  return Buffer.from(args[args.length - 1] ?? '', 'base64').toString('utf16le');
}

/** A runner answering every call with `answer` (a ToolResult, or a rejection), recording each call. */
function fakeRunner(answer: ToolResult | Error): { run: ToolRunner; calls: Call[] } {
  const calls: Call[] = [];
  const run: ToolRunner = (exe, args, options) => {
    calls.push({ exe, args: [...args], env: options.env, timeoutMs: options.timeoutMs, script: decode(args) });
    return answer instanceof Error ? Promise.reject(answer) : Promise.resolve(answer);
  };
  return { run, calls };
}

const ok = (json: unknown): ToolResult => ({ status: 0, stdout: `${JSON.stringify(json)}\r\n`, stderr: '' });
const FAILED: ToolResult = { status: 1, stdout: '', stderr: 'Add-Type : Cannot add type.' };
const TIMED_OUT: ToolResult = { status: null, stdout: '', stderr: '', error: 'spawnSync powershell.exe ETIMEDOUT' };

const FOUND = {
  found: true,
  matches: 1,
  client: { x: 8, y: 31, w: 800, h: 600 },
  primary: { left: 0, top: 0, right: 2560, bottom: 1440 },
  windowOnPrimaryMonitor: true,
  dpi: 144,
  dxgiPrimaryOutput: 1,
};

const BASE_ENV: NodeJS.ProcessEnv = { PATH: 'C:\\Windows\\System32', SystemRoot: 'C:\\Windows' };
const TITLE = 'Krate Demo Fixture: editor 7f3a';

function expectPowerShellRoute(call: Call | undefined): void {
  expect(call).toBeDefined();
  if (call === undefined) return;
  expect(call.exe).toBe('powershell.exe');
  expect(call.args.slice(0, 5)).toEqual(PREFIX);
  expect(call.args).toHaveLength(6);
  expect(call.timeoutMs).toBe(30_000);
  expect(call.script).toContain('Add-Type');
  // The whole command line stays under Windows' 32767-character limit.
  expect(['powershell.exe', ...call.args].join(' ').length).toBeLessThan(32_767);
}

describe('measureWindow (FR-023, FR-026)', () => {
  it('maps a found window', async () => {
    const { run } = fakeRunner(ok(FOUND));
    const m = await measureWindow(run, BASE_ENV, TITLE);
    expect(m).toEqual<WindowMeasurement>({
      found: true,
      matches: 1,
      client: { x: 8, y: 31, w: 800, h: 600 },
      primary: { left: 0, top: 0, right: 2560, bottom: 1440 },
      onPrimary: true,
      dxgiPrimaryOutput: 1,
      dpi: 144,
    });
  });

  it('passes the title only in the environment, through the PowerShell route', async () => {
    const { run, calls } = fakeRunner(ok(FOUND));
    const env = { ...BASE_ENV };
    await measureWindow(run, env, TITLE);
    expect(calls).toHaveLength(1);
    const call = calls[0];
    expectPowerShellRoute(call);
    expect(call?.env.KRATE_DEMO_WINDOW_TITLE).toBe(TITLE);
    expect(call?.env.PATH).toBe(BASE_ENV.PATH);
    expect(call?.args.some((a) => a.includes(TITLE))).toBe(false);
    expect(call?.script).not.toContain(TITLE);
    expect(call?.script).toContain('$env:KRATE_DEMO_WINDOW_TITLE');
    expect(call?.script).toContain('MeasureWindow');
    expect(call?.script).toContain('PrimaryOutputIndex');
    expect(env).toEqual(BASE_ENV); // the caller's environment is not changed
  });

  it('onPrimary needs the window on the primary monitor and its client area wholly inside it', async () => {
    const cases: [Partial<typeof FOUND>, boolean][] = [
      [{}, true],
      [{ client: { x: 0, y: 0, w: 2560, h: 1440 } }, true],
      [{ client: { x: 2000, y: 31, w: 800, h: 600 } }, false],
      [{ client: { x: -4, y: 31, w: 800, h: 600 } }, false],
      [{ client: { x: 8, y: 1000, w: 800, h: 600 } }, false],
      [{ client: { x: 8, y: 31, w: 0, h: 600 } }, false],
      [{ windowOnPrimaryMonitor: false }, false],
    ];
    for (const [change, expected] of cases) {
      const { run } = fakeRunner(ok({ ...FOUND, ...change }));
      expect((await measureWindow(run, BASE_ENV, TITLE)).onPrimary, JSON.stringify(change)).toBe(expected);
    }
  });

  it('keeps a null DXGI output and the match count of an ambiguous title', async () => {
    const { run } = fakeRunner(ok({ ...FOUND, matches: 2, dxgiPrimaryOutput: null }));
    const m = await measureWindow(run, BASE_ENV, TITLE);
    expect(m.found).toBe(true);
    expect(m.matches).toBe(2);
    expect(m.dxgiPrimaryOutput).toBeNull();
  });

  it('a window that is not there gives found: false with its match count', async () => {
    const { run } = fakeRunner(ok({ found: false, matches: 0 }));
    expect(await measureWindow(run, BASE_ENV, TITLE)).toEqual({ found: false, matches: 0 });
  });

  it.each([
    ['a non-zero exit', FAILED],
    ['a timeout', TIMED_OUT],
    ['unparsable output', { status: 0, stdout: 'not json', stderr: '' }],
    ['a found answer without its client rectangle', ok({ ...FOUND, client: undefined })],
    ['a fractional rectangle', ok({ ...FOUND, client: { x: 8.5, y: 31, w: 800, h: 600 } })],
  ] as [string, ToolResult][])('%s gives found: false', async (_name, answer) => {
    const { run } = fakeRunner(answer);
    expect(await measureWindow(run, BASE_ENV, TITLE)).toEqual({ found: false, matches: 0 });
  });

  it('a runner that rejects gives found: false', async () => {
    const { run } = fakeRunner(new Error('spawn powershell.exe ENOENT'));
    expect(await measureWindow(run, BASE_ENV, TITLE)).toEqual({ found: false, matches: 0 });
  });
});

describe('notificationState (FR-025, SC-020)', () => {
  const NAMES = [
    'QUNS_NOT_PRESENT',
    'QUNS_BUSY',
    'QUNS_RUNNING_D3D_FULL_SCREEN',
    'QUNS_PRESENTATION_MODE',
    'QUNS_ACCEPTS_NOTIFICATIONS',
    'QUNS_QUIET_TIME',
    'QUNS_APP',
  ];

  it.each(NAMES.map((name, i) => [i + 1, name] as const))('state %i is %s', async (code, name) => {
    const { run, calls } = fakeRunner(ok({ state: code }));
    expect(await notificationState(run, BASE_ENV)).toBe(name);
    expectPowerShellRoute(calls[0]);
    expect(calls[0]?.script).toContain('NotificationState');
    expect(calls[0]?.env).toEqual(BASE_ENV);
  });

  it.each([
    ['state 0', ok({ state: 0 })],
    ['state 8', ok({ state: 8 })],
    ['a non-integer state', ok({ state: '5' })],
    ['a non-zero exit', FAILED],
    ['a timeout', TIMED_OUT],
  ] as [string, ToolResult][])('%s is unknown', async (_name, answer) => {
    const { run } = fakeRunner(answer);
    expect(await notificationState(run, BASE_ENV)).toBe('unknown');
  });

  it('a runner that rejects is unknown', async () => {
    const { run } = fakeRunner(new Error('spawn powershell.exe ENOENT'));
    expect(await notificationState(run, BASE_ENV)).toBe('unknown');
  });
});

describe('primaryOutputIndex (PD10)', () => {
  it('returns the index of the primary output', async () => {
    const { run, calls } = fakeRunner(ok({ index: 2 }));
    expect(await primaryOutputIndex(run, BASE_ENV)).toBe(2);
    expectPowerShellRoute(calls[0]);
    expect(calls[0]?.script).toContain('PrimaryOutputIndex');
  });

  it.each([
    ['no primary output', ok({ index: null })],
    ['a negative index', ok({ index: -1 })],
    ['a non-zero exit', FAILED],
    ['a timeout', TIMED_OUT],
  ] as [string, ToolResult][])('%s gives null', async (_name, answer) => {
    const { run } = fakeRunner(answer);
    expect(await primaryOutputIndex(run, BASE_ENV)).toBeNull();
  });
});

describe('measurementForLog (DS9)', () => {
  const POSITION_KEYS = ['x', 'y', 'left', 'top', 'right', 'bottom'];

  function keysDeep(value: unknown): string[] {
    if (typeof value !== 'object' || value === null) return [];
    return Object.entries(value).flatMap(([k, v]) => [k, ...keysDeep(v)]);
  }

  it('keeps sizes, matches, dpi, onPrimary and dxgiPrimaryOutput, never a position or a monitor edge', () => {
    const m: WindowMeasurement = {
      found: true,
      matches: 1,
      client: { x: 8, y: 31, w: 800, h: 600 },
      primary: { left: 0, top: 0, right: 2560, bottom: 1440 },
      onPrimary: true,
      dxgiPrimaryOutput: 1,
      dpi: 144,
    };
    const logged = measurementForLog(m);
    expect(logged).toEqual({ found: true, matches: 1, width: 800, height: 600, dpi: 144, onPrimary: true,
      dxgiPrimaryOutput: 1 });
    expect(keysDeep(logged).filter((k) => POSITION_KEYS.includes(k))).toEqual([]);
  });

  it('a window that was not found logs found and matches only', () => {
    expect(measurementForLog({ found: false, matches: 0 })).toEqual({ found: false, matches: 0 });
  });
});

describe('listOutputs (correction 9)', () => {
  it("maps adapter 0's outputs without a position", async () => {
    const { run, calls } = fakeRunner(ok({
      outputs: [
        { index: 0, deviceName: '\\\\.\\DISPLAY2', width: 1920, height: 1080, primary: false },
        { index: 1, deviceName: '\\\\.\\DISPLAY1', width: 2560, height: 1440, primary: true },
      ],
    }));
    const outputs = await listOutputs(run, BASE_ENV);
    expect(outputs).toEqual([
      { index: 0, deviceName: '\\\\.\\DISPLAY2', width: 1920, height: 1080, primary: false },
      { index: 1, deviceName: '\\\\.\\DISPLAY1', width: 2560, height: 1440, primary: true },
    ]);
    for (const o of outputs) expect(Object.keys(o).sort()).toEqual(['deviceName', 'height', 'index', 'primary', 'width']);
    expectPowerShellRoute(calls[0]);
    expect(calls[0]?.script).toContain('Outputs');
  });

  it.each([
    ['a non-zero exit', FAILED],
    ['a timeout', TIMED_OUT],
    ['a malformed entry', ok({ outputs: [{ index: 0, deviceName: 'x', width: 1, primary: false }] })],
  ] as [string, ToolResult][])('%s gives no outputs', async (_name, answer) => {
    const { run } = fakeRunner(answer);
    expect(await listOutputs(run, BASE_ENV)).toEqual([]);
  });
});

describe('every query is read-only and goes through the runner (FR-016, FR-063)', () => {
  it('each script declares the same C# and sets per-monitor DPI awareness in it', async () => {
    const { run, calls } = fakeRunner(FAILED);
    await measureWindow(run, BASE_ENV, TITLE);
    await notificationState(run, BASE_ENV);
    await primaryOutputIndex(run, BASE_ENV);
    await listOutputs(run, BASE_ENV);
    expect(calls).toHaveLength(4);
    const scripts = calls.map((c) => c.script);
    expect(new Set(scripts).size).toBe(4);
    for (const script of scripts) {
      expect(script).toMatch(/^\$ErrorActionPreference = 'Stop'/);
      expect(script).toContain('SetThreadDpiAwarenessContext(new IntPtr(-4))');
    }
  });
});
