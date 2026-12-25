// A `ToolLauncher` whose process the test drives by hand (specs/krate-demo-phase15/plan.md section 7.1; tasks.md T011):
// text on stdout and stderr, `error` and `close`. It counts kills; a kill alone ends nothing, so a test can see that
// `createRunTool` waits for `close`.

import { EventEmitter } from 'node:events';
import { PassThrough } from 'node:stream';
import { finished } from 'node:stream/promises';

import type { ToolLauncher, ToolProcess, ToolSpawnOptions } from '../../src/assembly/ffmpeg.ts';

export class FakeToolProcess extends EventEmitter implements ToolProcess {
  readonly stdout = new PassThrough();
  readonly stderr = new PassThrough();
  kills = 0;

  kill(): boolean {
    this.kills += 1;
    return true;
  }

  /** Writes to stdout; resolves when the text has been read. */
  print(data: string | Uint8Array): Promise<void> {
    return write(this.stdout, data);
  }

  /** Writes to stderr; resolves when the text has been read. */
  printError(data: string | Uint8Array): Promise<void> {
    return write(this.stderr, data);
  }

  /** Node's `error` event, as for a program that does not exist. `close` follows it. */
  fail(error: Error): void {
    this.emit('error', error);
  }

  /** Node's `close` event, which comes after both output streams have ended. */
  async close(code: number | null): Promise<void> {
    const ended = Promise.all([finished(this.stdout), finished(this.stderr)]);
    this.stdout.end();
    this.stderr.end();
    await ended;
    this.emit('close', code);
  }
}

/** The stream hands its data on within the current turn of the event loop. Fake timers must leave `setImmediate` real. */
async function write(stream: PassThrough, data: string | Uint8Array): Promise<void> {
  stream.write(data);
  await new Promise<void>((resolve) => {
    setImmediate(resolve);
  });
}

export interface FakeToolLaunch {
  readonly exe: string; readonly args: readonly string[]; readonly options: ToolSpawnOptions;
}

export interface FakeToolLauncher {
  readonly launch: ToolLauncher;
  /** The one process every launch gives. */
  readonly process: FakeToolProcess;
  /** Every launch, in order. */
  readonly launches: readonly FakeToolLaunch[];
}

export function fakeToolLauncher(): FakeToolLauncher {
  const child = new FakeToolProcess();
  const launches: FakeToolLaunch[] = [];
  return {
    process: child,
    launches,
    launch: (exe, args, options) => {
      launches.push({ exe, args, options });
      return child;
    },
  };
}
