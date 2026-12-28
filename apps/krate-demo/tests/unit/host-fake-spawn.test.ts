// The fake demo host as a real child process: spawn, ready, request, exit code delivery (specs/krate-demo-phase5/
// plan.md section 7.3 "framing" row; FR-126; tasks.md T036). Real timers, no wall-clock bar. The spawn cases are
// EXPECTED RED until T063 fills `spawnHost` (src/host/launcher.ts). The last case drives `FakeHostCore` in memory with
// every valid request fixture of contracts/host-protocol/ and checks every line the fake writes against the schemas.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';

import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject } from 'ajv/dist/2020.js';
import { afterEach, describe, expect, it } from 'vitest';

import type { Clock } from '../../src/host/clock.ts';
import { spawnHost } from '../../src/host/launcher.ts';
import type { HostProcessLike } from '../../src/host/launcher.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';

const FAKE_HOST = fileURLToPath(new URL('../helpers/fake-host.ts', import.meta.url));
const PROTOCOL_DIR = fileURLToPath(new URL('../../contracts/host-protocol/', import.meta.url));
const PRESENTATION_DIR = fileURLToPath(new URL('../../contracts/presentation/', import.meta.url));
const ID_PREFIX = 'urn:krate-demo:host-protocol:v1:';

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/**
 * Every schema of contracts/host-protocol/ and of contracts/presentation/, whose documents the `presentation.*` methods
 * carry, in one Ajv2020 strict instance (as the contract test loads them).
 */
function protocolAjv(): Ajv2020 {
  const ajv = new Ajv2020({ strict: true, allErrors: true });
  for (const dir of [PROTOCOL_DIR, PRESENTATION_DIR]) {
    for (const name of fs.readdirSync(dir).filter((n) => n.endsWith('.schema.json'))) {
      ajv.addSchema(JSON.parse(fs.readFileSync(path.join(dir, name), 'utf8')) as AnySchemaObject);
    }
  }
  return ajv;
}

const ajv = protocolAjv();

/** The Ajv errors of `message` against `<stem>#/$defs/<def>`, or [] when it validates. */
function schemaErrors(stem: string, def: string, message: unknown): string[] {
  const validate = ajv.getSchema(`${ID_PREFIX}${stem}#/$defs/${def}`);
  if (validate === undefined) return [`no schema ${stem}#/$defs/${def}`];
  if (validate(message)) return [];
  return (validate.errors ?? []).map((e) => `${stem} ${e.instancePath} ${e.message ?? ''}`);
}

const stemOf = (method: string): string => method.replace('.', '-');

/** True when the method's own `$defs.response` is an error reply (`window.setTheme`), as src/host/schemas.ts decides it. */
function responseIsError(stem: string): boolean {
  const schema = JSON.parse(fs.readFileSync(path.join(PROTOCOL_DIR, `${stem}.schema.json`), 'utf8')) as {
    readonly $defs: { readonly response: { readonly required: readonly string[] } };
  };
  return schema.$defs.response.required.includes('error');
}

/** stdout lines of a child, read in order; `next` waits for the first line after the last one taken that matches. */
class LineQueue {
  private readonly lines: string[] = [];
  private waiter: (() => void) | undefined;

  constructor(child: HostProcessLike) {
    createInterface({ input: child.stdout, crlfDelay: Infinity }).on('line', (line) => {
      this.lines.push(line);
      this.waiter?.();
    });
  }

  async next(match: (message: Record<string, unknown>) => boolean): Promise<Record<string, unknown>> {
    for (;;) {
      const line = this.lines.shift();
      if (line === undefined) {
        await new Promise<void>((resolve) => (this.waiter = resolve));
        continue;
      }
      const message: unknown = JSON.parse(line);
      if (isRecord(message) && match(message)) return message;
    }
  }
}

const children: HostProcessLike[] = [];

function startFakeHost(args: readonly string[]): { child: HostProcessLike; exit: Promise<[number | null, NodeJS.Signals | null]> } {
  // The fake host reads no variable; SystemRoot is the one Windows itself needs to start a process.
  const child = spawnHost(process.execPath, [FAKE_HOST, ...args], { SystemRoot: process.env.SystemRoot });
  children.push(child);
  const exit = new Promise<[number | null, NodeJS.Signals | null]>((resolve) => {
    child.once('exit', (code, signal) => {
      resolve([code, signal]);
    });
  });
  return { child, exit };
}

function send(child: HostProcessLike, id: number, method: string): void {
  child.stdin.write(`${JSON.stringify({ jsonrpc: '2.0', protocol: 1, id, method, params: {} })}\n`);
}

afterEach(() => {
  for (const child of children.splice(0)) child.kill();
});

describe('the fake host as a real child (spawnHost, node tests/helpers/fake-host.ts)', () => {
  it('writes a host.ready with protocol 1 that validates against host-ready.schema.json as its first line', async () => {
    const { child } = startFakeHost([]);
    const lines = new LineQueue(child);
    const first = await lines.next(() => true);
    expect(first.method).toBe('host.ready');
    expect(first.protocol).toBe(1);
    expect(schemaErrors('host-ready', 'notification', first)).toEqual([]);
  });

  it('answers host.ping with a result carrying the request id', async () => {
    const { child } = startFakeHost([]);
    const lines = new LineQueue(child);
    await lines.next((m) => m.method === 'host.ready');
    send(child, 41, 'host.ping');
    const reply = await lines.next((m) => 'id' in m);
    expect(reply.id).toBe(41);
    expect(reply.result).toBeDefined();
    expect(schemaErrors('host-ping', 'response', reply)).toEqual([]);
  });

  it('with --exit-on host.shutdown 7, host.shutdown makes the child exit with code 7, delivered on exit', async () => {
    const { child, exit } = startFakeHost(['--exit-on', 'host.shutdown', '7']);
    const lines = new LineQueue(child);
    await lines.next((m) => m.method === 'host.ready');
    send(child, 1, 'host.shutdown');
    const [code] = await exit;
    expect(code).toBe(7);
  });
});

describe("the fake host's own messages", () => {
  /** A clock whose interval the test fires by hand (no timer runs). */
  function manualClock(): Clock & { beat(): void } {
    let tick: (() => void) | undefined;
    let now = 1000;
    return {
      now: () => now,
      setTimeout: () => undefined,
      clearTimeout: () => undefined,
      setInterval: (fn) => {
        tick = fn;
        return 1;
      },
      clearInterval: () => {
        tick = undefined;
      },
      beat: () => {
        now += 250;
        tick?.();
      },
    };
  }

  it('every line it writes for every valid request fixture validates against the protocol schemas', () => {
    const clock = manualClock();
    const core = new FakeHostCore({ clock, dump: [] });
    const out: string[] = [];
    core.attach((line) => out.push(line));
    clock.beat();
    core.setUiBusy({ method: 'plugin.load', id: 3, startedNs: '1000000000' });
    core.freezeUiPump();
    clock.beat();

    const fixtures = path.join(PROTOCOL_DIR, 'fixtures', 'valid');
    const pending = new Map<number, string>();
    let id = 100;
    for (const stem of fs.readdirSync(fixtures)) {
      for (const name of fs.readdirSync(path.join(fixtures, stem)).filter((n) => n.startsWith('request'))) {
        const fixture: unknown = JSON.parse(fs.readFileSync(path.join(fixtures, stem, name), 'utf8'));
        if (!isRecord(fixture) || typeof fixture.method !== 'string') continue;
        const request: Record<string, unknown> = { ...fixture };
        delete request.$target;
        id += 1;
        pending.set(id, fixture.method);
        core.handleLine(JSON.stringify({ ...request, id }));
      }
    }
    expect(core.received.map((r) => r.method)).toContain('host.shutdown');

    const failures: string[] = [];
    const answered = new Set<number>();
    const answeredByError = new Set<string>();
    for (const line of out) {
      const message: unknown = JSON.parse(line);
      if (!isRecord(message)) {
        failures.push(`not an object: ${line}`);
      } else if (typeof message.method === 'string') {
        failures.push(...schemaErrors(stemOf(message.method), 'notification', message));
      } else if (typeof message.id === 'number' && pending.has(message.id)) {
        answered.add(message.id);
        const method = pending.get(message.id) ?? '';
        const byError = 'error' in message && !responseIsError(stemOf(method));
        if (byError) answeredByError.add(method);
        failures.push(...(byError
          ? schemaErrors('common', 'error', message)
          : schemaErrors(stemOf(method), 'response', message)));
      } else {
        failures.push(`unmatched line: ${line}`);
      }
    }
    expect(failures).toEqual([]);
    expect([...pending.keys()].filter((k) => !answered.has(k))).toEqual([]);
    // The fake's plugin has no Presentation API: `getCapabilities` says so in its result, the other seven are refused.
    expect([...answeredByError].sort()).toEqual([
      'presentation.clearAllHighlights', 'presentation.getSchema', 'presentation.getState', 'presentation.performAction',
      'presentation.resetState', 'presentation.setState', 'presentation.waitForOperation',
    ]);
  });
});
