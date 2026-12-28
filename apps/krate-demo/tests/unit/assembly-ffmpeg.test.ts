// The process starter of the assembly part (specs/krate-demo-phase15/tasks.md T011; plan section 3.9, PD16, PD20; spec
// FR-054, FR-055, SC-006 "stall and stop"): the real `createRunTool` on a process driven by hand and a faked clock, and
// on Node itself as a real child.

import { getEventListeners } from 'node:events';
import * as fs from 'node:fs';
import * as path from 'node:path';

import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { AssemblyError } from '../../src/assembly/errors.ts';
import {
  createRunTool, requireEnded, requireSuccess, runTool, STALL_MS, toolSpawnOptions,
} from '../../src/assembly/ffmpeg.ts';
import type { ToolEnd, ToolJob } from '../../src/assembly/ffmpeg.ts';
import { systemClock } from '../../src/host/clock.ts';
import { fakeToolLauncher } from '../helpers/fake-tool-process.ts';
import type { FakeToolLauncher, FakeToolProcess } from '../helpers/fake-tool-process.ts';
import { stripComments } from '../helpers/strip-comments.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const ENV = { MARK: 'passed on' };

function job(members: Partial<ToolJob> = {}): ToolJob {
  return {
    exe: 'C:\\tools\\ffmpeg.exe', args: ['-progress', 'pipe:1', 'a & b.mp4'], cwd: 'C:\\work', env: ENV,
    signal: new AbortController().signal, ...members,
  };
}

interface Started extends FakeToolLauncher {
  readonly end: Promise<ToolEnd>;
  /** Whether the promise has settled, after everything that is due has run. */
  readonly settled: () => Promise<boolean>;
}

function start(members: Partial<ToolJob> = {}): Started {
  const fake = fakeToolLauncher();
  const end = createRunTool(fake.launch)(job(members), systemClock);
  let done = false;
  const mark = (): void => {
    done = true;
  };
  end.then(mark, mark);
  return {
    ...fake, end,
    settled: async () => {
      await new Promise<void>((resolve) => {
        setImmediate(resolve);
      });
      return done;
    },
  };
}

// `systemClock` reads the global timers at each call, so these drive it. `setImmediate` stays real.
beforeEach(() => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
});
afterEach(() => {
  vi.useRealTimers();
});

describe('starting a tool (FR-054)', () => {
  it('the options are pinned: no shell, no window, no input', async () => {
    const pinned = { cwd: 'C:\\work', env: ENV, shell: false, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] };
    expect(toolSpawnOptions({ cwd: 'C:\\work', env: ENV })).toEqual(pinned);

    const tool = start();
    expect(tool.launches).toEqual([
      { exe: 'C:\\tools\\ffmpeg.exe', args: ['-progress', 'pipe:1', 'a & b.mp4'], options: pinned },
    ]);
    await tool.process.close(0);
    await tool.end;
  });

  it('the source names one way to start a process', () => {
    const file = path.join(import.meta.dirname, '../../src/assembly/ffmpeg.ts');
    const source = stripComments(fs.readFileSync(file, 'utf8'));
    expect(source.match(/child_process/g)).toHaveLength(1);
    expect(source).toMatch(/^import \{ spawn \} from 'node:child_process';\r?$/m);
  });

  it('an exit gives the status, the output and the last frame', async () => {
    const tool = start();
    await tool.process.print('frame=7\nprogress=end\n');
    await tool.process.printError('a warning\n');
    expect(await tool.settled()).toBe(false);
    await tool.process.close(3);
    expect(await tool.end).toEqual({
      exitCode: 3, stdout: 'frame=7\nprogress=end\n', stderrTail: 'a warning\n', lastFrame: 7, ended: 'exit',
    });
    expect(tool.process.kills).toBe(0);
  });

  it('a tool without progress output has no last frame', async () => {
    const tool = start();
    await tool.process.print('{ "streams": [] }');
    await tool.process.close(0);
    expect(await tool.end).toMatchObject({ exitCode: 0, stdout: '{ "streams": [] }', lastFrame: null, ended: 'exit' });
  });

  it('an error event gives not_started with the message', async () => {
    const tool = start();
    tool.process.fail(new Error('spawn C:\\tools\\ffmpeg.exe ENOENT'));
    // Node gives the error number as the status of a program that never ran.
    await tool.process.close(-4058);
    expect(await tool.end).toEqual({
      exitCode: null, stdout: '', stderrTail: 'spawn C:\\tools\\ffmpeg.exe ENOENT', lastFrame: null,
      ended: 'not_started',
    });
  });

  it('a throwing launcher gives not_started with the message', async () => {
    const listeners = process.listenerCount('exit');
    const run = createRunTool(() => {
      throw new Error('spawn UNKNOWN');
    });
    expect(await run(job(), systemClock)).toEqual({
      exitCode: null, stdout: '', stderrTail: 'spawn UNKNOWN', lastFrame: null, ended: 'not_started',
    });
    expect(process.listenerCount('exit')).toBe(listeners);
    expect(vi.getTimerCount()).toBe(0);
  });
});

describe('the stall timer (FR-055, SC-006)', () => {
  /** Ends a job that has been killed for its stall. */
  async function expectStalled(tool: Started): Promise<void> {
    expect(tool.process.kills).toBe(1);
    await tool.process.close(null);
    expect(await tool.end).toMatchObject({ exitCode: null, ended: 'stalled' });
  }

  it('no kill at 59.9 s, stalled at 60 s', async () => {
    expect(STALL_MS).toBe(60_000);
    const tool = start();
    await tool.process.printError('last words\n');
    vi.advanceTimersByTime(59_900);
    expect(tool.process.kills).toBe(0);
    vi.advanceTimersByTime(100);
    expect(tool.process.kills).toBe(1);
    // The caller goes on only when the child has ended.
    expect(await tool.settled()).toBe(false);
    await expectStalled(tool);
    expect((await tool.end).stderrTail).toBe('last words\n');
  });

  it.each([
    ['only out_time_us', 'out_time_us=1000\nprogress=continue\n', 'out_time_us=2000\nprogress=continue\n'],
    ['only frame', 'frame=1\nprogress=continue\n', 'frame=2\nprogress=continue\n'],
    ['a frame, without a time', 'frame=1\nout_time_us=N/A\n', 'frame=2\nout_time_us=N/A\n'],
  ])('a report that grows starts the timer again: %s', async (_name, first, second) => {
    const tool = start();
    vi.advanceTimersByTime(59_900);
    await tool.process.print(first);
    vi.advanceTimersByTime(59_900);
    await tool.process.print(second);
    vi.advanceTimersByTime(59_900);
    expect(tool.process.kills).toBe(0);
    vi.advanceTimersByTime(100);
    await expectStalled(tool);
  });

  it.each([
    ['the same values', 'frame=5\nout_time_us=1000\nprogress=continue\n'],
    ['smaller values', 'frame=4\nout_time_us=900\nprogress=continue\n'],
    ['no numbers', 'frame=\nout_time_us=N/A\nprogress=continue\n'],
    ['another key', 'total_size=99999\nprogress=continue\n'],
  ])('a report that does not grow does not: %s', async (_name, report) => {
    const tool = start();
    await tool.process.print('frame=5\nout_time_us=1000\nprogress=continue\n');
    for (let i = 0; i < 5; i += 1) {
      vi.advanceTimersByTime(10_000);
      await tool.process.print(report);
    }
    vi.advanceTimersByTime(9_900);
    expect(tool.process.kills).toBe(0);
    vi.advanceTimersByTime(100);
    await expectStalled(tool);
  });

  it('reports that stay at 0 are no progress', async () => {
    const tool = start();
    vi.advanceTimersByTime(30_000);
    await tool.process.print('frame=0\nout_time_us=0\nprogress=continue\n');
    vi.advanceTimersByTime(30_000);
    await expectStalled(tool);
  });

  it('a job without progress output, such as ffprobe, ends at 60 s', async () => {
    const tool = start({ exe: 'C:\\tools\\ffprobe.exe', args: ['-of', 'json', 'a.mp4'] });
    await tool.process.print('{\n');
    vi.advanceTimersByTime(59_900);
    await tool.process.print('  "streams": [\n');
    expect(tool.process.kills).toBe(0);
    vi.advanceTimersByTime(100);
    await expectStalled(tool);
  });

  it('after the kill, progress and a stop change nothing', async () => {
    const stop = new AbortController();
    const tool = start({ signal: stop.signal });
    vi.advanceTimersByTime(60_000);
    await tool.process.print('frame=9\n');
    stop.abort();
    vi.advanceTimersByTime(600_000);
    await expectStalled(tool);
  });
});

describe('stopping (FR-055)', () => {
  it('an abort kills and gives stopped once the child has ended', async () => {
    const stop = new AbortController();
    const tool = start({ signal: stop.signal });
    await tool.process.print('frame=3\n');
    stop.abort();
    expect(tool.process.kills).toBe(1);
    expect(await tool.settled()).toBe(false);
    vi.advanceTimersByTime(600_000);
    expect(tool.process.kills).toBe(1);
    await tool.process.close(null);
    expect(await tool.end).toMatchObject({ exitCode: null, lastFrame: 3, ended: 'stopped' });
  });

  it('a kill that fails keeps the reason and waits for the end', async () => {
    const stop = new AbortController();
    const tool = start({ signal: stop.signal });
    stop.abort();
    tool.process.fail(new Error('kill EPERM'));
    expect(await tool.settled()).toBe(false);
    await tool.process.close(0);
    expect(await tool.end).toMatchObject({ stderrTail: 'kill EPERM', ended: 'stopped' });
  });

  it('an already aborted signal starts nothing', async () => {
    const tool = start({ signal: AbortSignal.abort() });
    expect(await tool.end).toEqual({ exitCode: null, stdout: '', stderrTail: '', lastFrame: null, ended: 'stopped' });
    expect(tool.launches).toEqual([]);
    expect(vi.getTimerCount()).toBe(0);
  });

  it.each([
    ['an exit', (child: FakeToolProcess) => child.close(0)],
    ['a stall', (child: FakeToolProcess) => {
      vi.advanceTimersByTime(60_000);
      return child.close(null);
    }],
    ['an error', (child: FakeToolProcess) => {
      child.fail(new Error('ENOENT'));
      return child.close(null);
    }],
  ])('nothing remains after %s: no exit listener, no abort listener, no timer', async (_name, finish) => {
    const { signal } = new AbortController();
    const listeners = process.listenerCount('exit');
    const tool = start({ signal });
    expect(process.listenerCount('exit')).toBe(listeners + 1);
    await finish(tool.process);
    await tool.end;
    expect(process.listenerCount('exit')).toBe(listeners);
    expect(getEventListeners(signal, 'abort')).toEqual([]);
    expect(vi.getTimerCount()).toBe(0);
  });

  it('the exit listener kills the child', async () => {
    const before = process.listeners('exit');
    const tool = start();
    const added = process.listeners('exit').filter((listener) => !before.includes(listener));
    expect(added).toHaveLength(1);
    added[0]?.call(process, 0);
    expect(tool.process.kills).toBe(1);
    await tool.process.close(null);
    await tool.end;
  });
});

describe('reading the output', () => {
  it('onFrame gets each growing frame', async () => {
    const frames: number[] = [];
    const tool = start({ onFrame: (frame) => frames.push(frame) });
    for (const frame of ['0', '12', '12', 'x', '11', '40']) {
      await tool.process.print(`frame=${frame}\nout_time_us=1\nprogress=continue\n`);
    }
    await tool.process.close(0);
    expect(frames).toEqual([12, 40]);
    expect((await tool.end).lastFrame).toBe(40);
  });

  it('progress text split at any byte reads the same', async () => {
    // Windows line ends, characters of two bytes, and a key that ends in a key that counts.
    const text = Buffer.from('frame=1\r\nout_time_us=N/A\r\ntitle=größer\r\ndrop_frame=99\r\nframe=23\r\nprogress=end\r\n');
    for (let at = 0; at <= text.length; at += 1) {
      const frames: number[] = [];
      const tool = start({ onFrame: (frame) => frames.push(frame) });
      await tool.process.print(text.subarray(0, at));
      await tool.process.print(text.subarray(at));
      await tool.process.close(0);
      expect(await tool.end).toMatchObject({ stdout: text.toString('utf8'), lastFrame: 23 });
      expect(frames).toEqual([1, 23]);
    }
  });

  it('stderrTail keeps the last 4096 characters', async () => {
    const tool = start();
    await tool.process.printError(`first${'x'.repeat(4000)}`);
    await tool.process.printError(`${'ö'.repeat(4090)}: last`);
    await tool.process.close(1);
    expect((await tool.end).stderrTail).toBe(`${'ö'.repeat(4090)}: last`);

    const long = start();
    await long.process.printError(`first${'x'.repeat(5000)}last`);
    await long.process.close(1);
    expect((await long.end).stderrTail).toBe(`${'x'.repeat(4092)}last`);
  });
});

describe('a real child', () => {
  const temp = useTempDir('krate-demo-p15-ffmpeg-');
  const TEST_TIMEOUT_MS = 30_000;

  /** A child script run by Node itself, through the launcher a render uses. */
  function run(source: string, members: Partial<ToolJob> = {}, args: readonly string[] = []): Promise<ToolEnd> {
    const script = path.join(temp.path, 'child.cjs');
    fs.writeFileSync(script, source);
    return runTool(job({
      exe: process.execPath, args: [script, ...args], cwd: temp.path, env: { ...process.env, ...ENV }, ...members,
    }), systemClock);
  }

  /** Prints its process ID and a first frame, then runs until it is killed. */
  const ENDLESS = `process.stdout.write('pid=' + process.pid + '\\nframe=1\\n'); setInterval(() => {}, 1000);`;

  function expectGone(end: ToolEnd): void {
    const pid = Number(/^pid=(\d+)$/m.exec(end.stdout)?.[1]);
    expect(pid).toBeGreaterThan(0);
    expect(() => process.kill(pid, 0)).toThrow(/ESRCH/);
  }

  it('has ended when a stall is reported', async () => {
    const end = await run(ENDLESS, {
      onFrame: () => {
        // The timer starts again with this report, so the clock moves on in the next turn.
        setImmediate(() => {
          vi.advanceTimersByTime(60_000);
        });
      },
    });
    expect(end).toMatchObject({ lastFrame: 1, ended: 'stalled' });
    expectGone(end);
  }, TEST_TIMEOUT_MS);

  it('has ended when a stop is reported', async () => {
    const stop = new AbortController();
    const end = await run(ENDLESS, {
      signal: stop.signal,
      onFrame: () => {
        stop.abort();
      },
    });
    expect(end).toMatchObject({ lastFrame: 1, ended: 'stopped' });
    expectGone(end);
  }, TEST_TIMEOUT_MS);

  it('gets its folder, its environment and its arguments unchanged', async () => {
    const argument = 'C:\\a b\\%PATH% & "c" | größer.mp4';
    const end = await run(
      `process.stdout.write(JSON.stringify([process.cwd(), process.env.MARK, process.argv[2]])); process.exitCode = 183;`,
      {}, [argument]);
    expect(end).toMatchObject({ exitCode: 183, stderrTail: '', ended: 'exit' });
    expect(JSON.parse(end.stdout)).toEqual([temp.path, ENV.MARK, argument]);
  }, TEST_TIMEOUT_MS);

  it('that does not exist, or is no program, is not_started', async () => {
    const missing = await run('', { exe: path.join(temp.path, 'missing.exe') });
    expect(missing).toMatchObject({ exitCode: null, ended: 'not_started' });
    expect(missing.stderrTail).toContain('ENOENT');

    const text = path.join(temp.path, 'text.exe');
    fs.writeFileSync(text, 'not a program');
    const unusable = await run('', { exe: text });
    expect(unusable).toMatchObject({ exitCode: null, ended: 'not_started' });
    expect(unusable.stderrTail).toContain('spawn');
  }, TEST_TIMEOUT_MS);
});

describe('requireEnded and requireSuccess', () => {
  function toolEnd(members: Partial<ToolEnd>): ToolEnd {
    return { exitCode: null, stdout: '', stderrTail: '', lastFrame: null, ended: 'exit', ...members };
  }

  function refusal(check: typeof requireEnded, end: ToolEnd): AssemblyError {
    try {
      check(end, 'the picture render');
    } catch (error) {
      if (error instanceof AssemblyError) return error;
      throw error;
    }
    throw new Error('the end was accepted');
  }

  it.each([
    ['stalled', 'stalled', 'the picture render made no progress for 60 s and was stopped:\nx265 [info]\nlast line'],
    ['stopped', 'stopped', 'the picture render was stopped'],
    ['not_started', 'tool_failed', 'the picture render could not start:\nx265 [info]\nlast line'],
  ] as const)('%s is refused by both as %s', (ended, code, message) => {
    for (const check of [requireEnded, requireSuccess]) {
      const error = refusal(check, toolEnd({ ended, stderrTail: 'x265 [info]\r\n\r\nlast line\r\n' }));
      expect(error.code).toBe(code);
      expect(error.message).toBe(message);
    }
  });

  it('status 0 passes both', () => {
    for (const check of [requireEnded, requireSuccess]) {
      expect(() => {
        check(toolEnd({ exitCode: 0, stderrTail: 'a warning' }), 'the picture render');
      }).not.toThrow();
    }
  });

  it.each([
    [1, 'the picture render ended with exit status 1:\nlast line'],
    [4294967274, 'the picture render ended with exit status 4294967274:\nlast line'],
    [null, 'the picture render ended without an exit status:\nlast line'],
  ])('status %s passes requireEnded and is tool_failed for requireSuccess', (exitCode, message) => {
    const end = toolEnd({ exitCode, stderrTail: 'last line\n' });
    expect(() => {
      requireEnded(end, 'the picture render');
    }).not.toThrow();
    const error = refusal(requireSuccess, end);
    expect(error.code).toBe('tool_failed');
    expect(error.message).toBe(message);
  });

  it('the message has the last 10 lines, and nothing after the reason without any', () => {
    const lines = Array.from({ length: 14 }, (_, i) => `line ${String(i + 1)}`);
    const error = refusal(requireSuccess, toolEnd({ exitCode: 1, stderrTail: lines.join('\n') }));
    expect(error.message.split('\n').slice(1)).toEqual(lines.slice(4));
    expect(refusal(requireSuccess, toolEnd({ exitCode: 1 })).message)
      .toBe('the picture render ended with exit status 1');
  });
});
