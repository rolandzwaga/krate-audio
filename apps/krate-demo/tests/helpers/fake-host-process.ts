// An in-memory `HostProcessLike` over a `FakeHostCore`, for the fake-timer adapter cases, and a launcher that records
// every spawn (specs/krate-demo-phase5/plan.md section 7.3, last paragraph; tasks.md T005 item 8, frozen API; T036
// fills the bodies). Like a real host it exits 0 after answering `host.shutdown` and after its stdin closes (plan
// section 3.20, `host.exiting`); `kill()` ends it with signal SIGTERM, as Node reports a killed child on Windows.

import { EventEmitter } from 'node:events';
import { PassThrough } from 'node:stream';

import type { HostLauncher, HostProcessLike } from '../../src/host/launcher.ts';
import { FakeHostCore } from './fake-host-core.ts';

class FakeHostProcess extends EventEmitter implements HostProcessLike {
  readonly pid: number;
  readonly stdin = new PassThrough();
  readonly stdout = new PassThrough();
  readonly stderr = new PassThrough();
  private readonly core: FakeHostCore;
  private exited = false;

  constructor(core: FakeHostCore) {
    super();
    this.core = core;
    this.pid = core.hostPid;
    let pending = '';
    this.stdin.setEncoding('utf8');
    this.stdin.on('data', (chunk: string) => {
      const lines = (pending + chunk).split('\n');
      pending = lines.pop() ?? '';
      for (const line of lines) if (!this.exited) core.handleLine(line);
    });
    this.stdin.on('end', () => {
      if (this.exited) return;
      core.stopHeartbeats();
      core.notify('host.exiting', { reason: 'stdin_closed' });
      this.exitWith(0);
    });
    core.onExitRequest((code) => {
      this.exitWith(code);
    });
    core.attach((line) => {
      if (!this.stdout.writableEnded) this.stdout.write(`${line}\n`);
    });
  }

  kill(): boolean {
    if (this.exited) return false;
    this.exitWith(null, 'SIGTERM');
    return true;
  }

  /** Ends the process: stops the heartbeats, then on the next tick emits `'exit'` and closes stdout and stderr. */
  exitWith(code: number | null, signal: NodeJS.Signals | null = null): void {
    if (this.exited) return;
    this.exited = true;
    this.core.stopHeartbeats();
    process.nextTick(() => {
      this.emit('exit', code, signal);
      this.closeStdout();
      this.stderr.end();
    });
  }

  /** The host closes its stdout (the adapter sees end of stream) without exiting. */
  closeStdout(): void {
    this.core.stopHeartbeats();
    if (!this.stdout.writableEnded) this.stdout.end();
  }
}

export function createFakeHostProcess(
  core: FakeHostCore,
): HostProcessLike & { exitWith(code: number | null, signal?: NodeJS.Signals | null): void; closeStdout(): void } {
  return new FakeHostProcess(core);
}

export function fakeLauncher(make?: () => FakeHostCore): {
  launcher: HostLauncher;
  spawns: { exe: string; args: readonly string[]; env: NodeJS.ProcessEnv }[];
  last(): ReturnType<typeof createFakeHostProcess>;
} {
  const spawns: { exe: string; args: readonly string[]; env: NodeJS.ProcessEnv }[] = [];
  const processes: ReturnType<typeof createFakeHostProcess>[] = [];
  const launcher: HostLauncher = (exe, args, env) => {
    spawns.push({ exe, args: [...args], env: { ...env } });
    const child = createFakeHostProcess(make ? make() : new FakeHostCore());
    processes.push(child);
    return child;
  };
  return {
    launcher,
    spawns,
    last: () => {
      const child = processes.at(-1);
      if (child === undefined) throw new Error('fakeLauncher: nothing was spawned');
      return child;
    },
  };
}
