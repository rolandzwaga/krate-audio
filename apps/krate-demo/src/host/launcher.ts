// Starting the demo host process (specs/krate-demo-phase5/plan.md section 3.21 `launcher.ts`; FR-100, FR-110). This
// module is the only one in src/ that imports child_process (FR-110, FR-137).

import { spawn } from 'node:child_process';
import type { ChildProcessWithoutNullStreams } from 'node:child_process';
import type { Readable, Writable } from 'node:stream';

export interface HostProcessLike {
  readonly pid: number | undefined;
  readonly stdin: Writable;
  readonly stdout: Readable;
  readonly stderr: Readable;
  kill(): boolean;
  once(event: 'exit', l: (code: number | null, signal: NodeJS.Signals | null) => void): this;
}

export type HostLauncher = (exe: string, args: readonly string[], env: NodeJS.ProcessEnv) => HostProcessLike;

/**
 * `spawn(exe, args, { stdio: ['pipe', 'pipe', 'pipe'], windowsHide: true, env })` (Node v24 `child_process`,
 * https://nodejs.org/docs/latest-v24.x/api/child_process.html, `child_process.spawn`).
 *
 * A child that could not be spawned emits `'error'`, and "the `'exit'` event may or may not fire after an error has
 * occurred" (same page, `Event: 'error'`). The listener here keeps that error from being an uncaught exception in the
 * orchestrator, and when the child never spawned and Node delivers no `'exit'`, it delivers one (code and signal null),
 * so the adapter sees the end of the host it asked for through the one event `HostProcessLike` carries.
 */
export const spawnHost: HostLauncher = (exe, args, env) => {
  const child = spawn(exe, args, { stdio: ['pipe', 'pipe', 'pipe'], windowsHide: true, env });
  let spawned = false;
  let exited = false;
  child.once('spawn', () => {
    spawned = true;
  });
  child.once('exit', () => {
    exited = true;
  });
  child.on('error', () => {
    if (spawned) return; // a failed kill: `kill()` already answered false
    setImmediate(() => {
      if (!exited) child.emit('exit', null, null);
    });
  });
  return new SpawnedHost(child);
};

/** `HostProcessLike` over a spawned child (its `pid` is an optional property in `@types/node`, a required one here). */
class SpawnedHost implements HostProcessLike {
  readonly #child: ChildProcessWithoutNullStreams;

  constructor(child: ChildProcessWithoutNullStreams) {
    this.#child = child;
  }

  get pid(): number | undefined {
    return this.#child.pid;
  }

  get stdin(): Writable {
    return this.#child.stdin;
  }

  get stdout(): Readable {
    return this.#child.stdout;
  }

  get stderr(): Readable {
    return this.#child.stderr;
  }

  kill(): boolean {
    return this.#child.kill();
  }

  once(event: 'exit', l: (code: number | null, signal: NodeJS.Signals | null) => void): this {
    this.#child.once(event, l);
    return this;
  }
}
