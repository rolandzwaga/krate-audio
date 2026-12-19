// PD3 (specs/krate-demo-phase10/plan.md section 3.12 rows `src/host/types.ts:32-46` and `src/host/adapter.ts:686-739`;
// tasks.md T017): an `onEvent` given in `HostSessionOptions` is registered before the open sequence awaits `host.ready`,
// so it sees `host.ready` (its pid and host version) before `openHostSession` resolves, then every later notification
// in arrival order. A listener that throws does not break the session; without `onEvent` nothing changes.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, HostSessionOptions } from '../../src/host/index.ts';
import type { HostEvent, ParameterIdMap, VstParamId } from '../../src/host/types.ts';
import { FAKE_HOST_PID, FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const PARAMETER_MAP: ParameterIdMap = { entries: [{ semanticId: 'output.gain', vstId: 0 as VstParamId }] };

/** A fixture-shaped dump entry (fixture_ids.h: kGainId = 0), schema-valid per plugin-listParameters.schema.json. */
const FIXTURE_DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: '', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false, isHidden: false,
    isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.5',
  },
];

function makeDir(dir: string): string {
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

/** Lets nextTick, microtasks and stream events run (setImmediate is not faked); the fake clock does not move. */
async function flush(rounds = 20): Promise<void> {
  for (let i = 0; i < rounds; i += 1) {
    await new Promise<void>((resolve) => {
      setImmediate(resolve);
    });
  }
}

/** Every event but the heartbeats, which arrive on the fake clock and say nothing about order here. */
function notHeartbeats(events: readonly HostEvent[]): HostEvent[] {
  return events.filter((e) => e.method !== 'host.heartbeat');
}

describe('host adapter: HostSessionOptions.onEvent (PD3)', () => {
  const temp = useTempDir('krate-demo-p10-on-event-');
  let close: (() => Promise<unknown>) | undefined;

  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'performance'] });
  });

  afterEach(async () => {
    const end = close;
    close = undefined;
    if (end !== undefined) await end();
    vi.useRealTimers();
  });

  /** Opens a session on the fake host with `onEvent` (when given); the fake answers every method by default. */
  async function openSession(
    onEvent?: HostSessionOptions['onEvent'],
  ): Promise<{ host: HostAdapter; core: FakeHostCore }> {
    const stubs = stubVst3Roots(temp.path);
    const hostExe = path.join(makeDir(path.join(temp.path, 'bin')), 'krate_demo_host.exe');
    fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');

    const core = new FakeHostCore({ dump: FIXTURE_DUMP });
    const fake = fakeLauncher(() => core);
    core.on('host.shutdown', (_params, id) => {
      core.reply(id, { exiting: true });
      setImmediate(() => {
        const child = fake.last();
        child.closeStdout();
        child.exitWith(0, null);
      });
    });

    const host = await openHostSession({
      hostExe,
      modulePath: makeDir(path.join(temp.path, 'build', 'Fixture.vst3')),
      parameterMap: PARAMETER_MAP,
      presetMap: { entries: [] },
      recordDir: makeDir(path.join(temp.path, 'record')),
      workDir: makeDir(path.join(temp.path, 'work')),
      launcher: fake.launcher,
      env: { ...stubs.overrides },
      ...(onEvent === undefined ? {} : { onEvent }),
    });
    close = () => host.shutdown();
    return { host, core };
  }

  it('sees host.ready before openHostSession resolves, then later notifications in arrival order', async () => {
    const events: HostEvent[] = [];
    let opened = false;
    const readyBeforeOpen: boolean[] = [];
    const pending = openSession((event) => {
      if (event.method === 'host.ready') readyBeforeOpen.push(!opened);
      events.push(event);
    }).then((session) => {
      opened = true;
      return session;
    });
    const { core } = await pending;

    expect(readyBeforeOpen).toEqual([true]);
    const ready = notHeartbeats(events)[0];
    expect(ready?.method).toBe('host.ready');
    if (ready?.method !== 'host.ready') throw new Error('unreachable: checked above');
    expect(ready.params.pid).toBe(FAKE_HOST_PID);
    expect(ready.params.hostVersion).toBe('0.0.0');

    core.notify('plugin.edit', { phase: 'begin', id: 0, thread: 'ui', origin: 'plugin' });
    core.notify('plugin.edit', { phase: 'perform', id: 0, value: 0.75, thread: 'ui', origin: 'plugin' });
    core.notify('editor.closed', { byUser: true });
    await flush();

    expect(notHeartbeats(events).map((e) => e.method)).toEqual([
      'host.ready', 'plugin.edit', 'plugin.edit', 'editor.closed',
    ]);
    const later = notHeartbeats(events).slice(1).map((e) => e.params);
    expect(later).toEqual([
      { phase: 'begin', id: 0, thread: 'ui', origin: 'plugin' },
      { phase: 'perform', id: 0, value: 0.75, thread: 'ui', origin: 'plugin' },
      { byUser: true },
    ]);
  });

  it('a listener that throws does not break the session', async () => {
    let calls = 0;
    const { host, core } = await openSession(() => {
      calls += 1;
      throw new Error('listener failure');
    });
    core.notify('editor.closed', { byUser: false });
    await flush();
    expect(calls).toBeGreaterThanOrEqual(2); // host.ready and editor.closed reached it

    // The session still answers requests and ends cleanly.
    await expect(host.getParameter('output.gain')).resolves.toBeTypeOf('number');
    const end = close;
    close = undefined;
    const outcome = await end?.();
    expect((outcome as { outcome: string } | undefined)?.outcome).toBe('stopped');
  });

  it('without onEvent the session opens and sends the same requests', async () => {
    const withListener = await openSession(() => undefined);
    const sentWith = withListener.core.received.map((r) => r.method);
    const infoWith = withListener.host.pluginInfo();
    const first = close;
    close = undefined;
    await first?.();

    const without = await openSession();
    expect(without.core.received.map((r) => r.method)).toEqual(sentWith);
    expect(without.host.pluginInfo()).toStrictEqual(infoWith);
  });
});
