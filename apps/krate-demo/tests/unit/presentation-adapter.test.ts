// SC-021 headless: the host-level PresentationAdapter (specs/krate-demo-phase5/spec.md FR-107, SC-021 "Gate
// (headless)"; plan.md section 3.22 and section 7.3 row "SC-021 headless"; tasks.md T039), and SC-008's rungs
// (specs/krate-demo-phase12/spec.md FR-016, FR-017; plan.md section 3.6): rung 2 is the plugin's own API, or
// `not_available` on an older host; rungs 3 and 4 are refused by name, `setTheme` always rejects `unsupported`, and `setZoomStep` is a close / reseed / reopen from a zoom-seed descriptor given as data. Driven through
// `openHostSession` on the in-memory fake host with vitest fake timers (no real process, no window).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, ParameterIdMap, SeedFile, ZoomSeedDescriptor } from '../../src/host/index.ts';
import type { EditorInfo, VstParamId } from '../../src/host/types.ts';
import { createHostPresentationAdapter } from '../../src/presentation/index.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import type { FakeHostOptions } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const PARAMETER_MAP: ParameterIdMap = {
  entries: [
    { semanticId: 'gain', vstId: 0 as VstParamId },
    { semanticId: 'bypass', vstId: 1 as VstParamId },
  ],
};

/** A fixture-shaped dump (fixture_ids.h: kGainId = 0, kBypassId = 1), schema-valid per plugin-listParameters.schema.json. */
const FIXTURE_DUMP: readonly unknown[] = [
  {
    index: 0, id: 0, title: 'Gain', shortTitle: 'Gain', units: '', stepCount: 0, defaultNormalizedValue: 0.5,
    unitId: 0, flags: 1, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false, isHidden: false,
    isProgramChange: false, isBypass: false, value: 0.5, valueString: '0.5',
  },
  {
    index: 1, id: 1, title: 'Bypass', shortTitle: 'Bypass', units: '', stepCount: 1, defaultNormalizedValue: 0,
    unitId: 0, flags: 65537, canAutomate: true, isReadOnly: false, isWrapAround: false, isList: false, isHidden: false,
    isProgramChange: false, isBypass: true, value: 0, valueString: 'Off', valueStrings: ['Off', 'On'],
  },
];

/** Test data in the shape of a plugin's zoom seed (editor_zoom.h:28's five steps); no plugin is named. */
const ZOOM: ZoomSeedDescriptor = { relativePath: 'Krate Audio/Seeded/ui_state.json', key: 'zoom_percent', steps: [1, 1.25, 1.5, 1.75, 2] };
const ZOOM_SEED: SeedFile = { relativePath: ZOOM.relativePath, content: `${JSON.stringify({ zoom_percent: 100, kept: 'unchanged' })}\n` };

/** What the fake host's `window.info` answers after the reopen at step 2. */
const INFO_AT_150: EditorInfo = {
  open: true,
  visible: true,
  width: 1440,
  height: 900,
  contentScale: 1,
  contentScaleSupported: true,
  canResize: false,
  offeredMonitorScale: null,
};

function makeDir(dir: string): string {
  fs.mkdirSync(dir, { recursive: true });
  return dir;
}

/** Awaits `promise`, expects it to reject with an Error, and returns that Error. */
async function rejectionOf(promise: Promise<unknown>): Promise<Error> {
  try {
    await promise;
  } catch (error) {
    expect(error).toBeInstanceOf(Error);
    return error as Error;
  }
  throw new Error('expected a rejection, the promise resolved');
}

describe('SC-021 headless: the host-level PresentationAdapter (FR-107)', () => {
  const temp = useTempDir('krate-demo-p5-');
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

  /** One session on the fake host; the shutdown answer ends the fake child as a real host would. */
  async function openSession(
    extra: { readonly seeds?: readonly SeedFile[]; readonly zoomSeed?: ZoomSeedDescriptor } = {},
    fakeOptions: Pick<FakeHostOptions, 'rung' | 'onPresentation'> = {},
  ): Promise<{
    readonly host: HostAdapter;
    readonly core: FakeHostCore;
  }> {
    const stubs = stubVst3Roots(temp.path);
    const hostExe = path.join(makeDir(path.join(temp.path, 'bin')), 'krate_demo_host.exe');
    fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');

    const core = new FakeHostCore({ dump: FIXTURE_DUMP, ...fakeOptions });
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
      ...extra,
    });
    close = () => host.shutdown();
    return { host, core };
  }

  it.each([
    [2, 'plugin_api'], [1, 'not_available'],
  ] as const)('names the plan section 8 rungs; with a rung-%i host, rung 2 is %s', async (rung, second) => {
    const { host } = await openSession({}, { rung });
    const presentation = createHostPresentationAdapter(host);
    expect(presentation.component).toBe('presentation');
    expect(presentation.rungs).toEqual({ 1: 'host', 2: second, 3: 'refused', 4: 'refused' });
  });

  it('with a rung-2 host the adapter performs an action by the API of the plugin (SC-008)', async () => {
    const started = { apiVersion: { major: 1, minor: 0 }, operationId: 1, status: 'accepted' };
    const { host, core } = await openSession({}, { onPresentation: () => ({ result: { response: started } }) });
    const presentation = createHostPresentationAdapter(host);
    const before = core.received.length;
    const request = { elementId: 'main.filter_tab', action: 'select' } as const;
    expect(await presentation.api.performAction(request)).toEqual({ ok: true, value: started });
    expect(core.received.slice(before).map(({ method, params }) => ({ method, params }))).toEqual([
      { method: 'presentation.performAction', params: { request } },
    ]);
  });

  it('with a rung-1 host rung 2 rejects not_available, sends nothing, and window operations still work (SC-008)', async () => {
    const { host, core } = await openSession({}, { rung: 1 });
    const presentation = createHostPresentationAdapter(host);
    const before = core.received.length;
    const error = await rejectionOf(presentation.api.performAction({ elementId: 'main.filter_tab', action: 'select' }));
    expect(error).toMatchObject({ name_: 'unsupported', data: { rung: 2, answer: 'not_available', hostVersion: '0.0.0' } });
    expect(core.received.slice(before)).toEqual([]);

    expect(await presentation.openEditor('krate-demo-rung-test')).toEqual({ width: 960, height: 600, contentScale: 1 });
    expect(await presentation.focusWindow()).toEqual({ foreground: true });
    expect((await presentation.editorSize()).open).toBe(true);
    await presentation.closeEditor();
    expect(core.received.slice(before).map((r) => r.method)).toEqual([
      'editor.open', 'window.focus', 'window.info', 'editor.close',
    ]);
  });

  it.each(['presentation_not_supported', 'presentation_transport_failed'] as const)(
    'a rung-2 call that fails with %s makes no call on another rung (SC-008)',
    async (name) => {
      const { host, core } = await openSession({}, { onPresentation: () => ({ error: name }) });
      const presentation = createHostPresentationAdapter(host);
      const before = core.received.length;
      await expect(presentation.api.performAction({ elementId: 'main.filter_tab', action: 'select' }))
        .rejects.toMatchObject({ name_: name });
      expect(core.received.slice(before).map((r) => r.method)).toEqual(['presentation.performAction']);
    },
  );

  it('setZoomStep without a descriptor rejects unsupported and sends nothing', async () => {
    const { host, core } = await openSession();
    const presentation = createHostPresentationAdapter(host);
    const before = core.received.length;
    for (const step of [0, 2, 4]) {
      await expect(presentation.setZoomStep(step), `step ${String(step)}`).rejects.toMatchObject({ name_: 'unsupported' });
    }
    expect(core.received.slice(before)).toEqual([]);
  });

  it('requestRung(3) and requestRung(4) are refused naming the rung; nothing is sent', async () => {
    const { host, core } = await openSession();
    const presentation = createHostPresentationAdapter(host);
    const before = core.received.length;
    for (const rung of [3, 4] as const) {
      const error = await rejectionOf(presentation.requestRung(rung));
      expect(error.message, `rung ${String(rung)}`).toContain('refused');
      expect(error.message, `rung ${String(rung)}`).toMatch(new RegExp(String.raw`\brung ${String(rung)}\b`, 'i'));
    }
    expect(core.received.slice(before)).toEqual([]);
  });

  it('setTheme rejects unsupported', async () => {
    const { host } = await openSession();
    const presentation = createHostPresentationAdapter(host);
    await expect(presentation.setTheme('dark')).rejects.toMatchObject({ name_: 'unsupported' });
  });

  it('with a descriptor, setZoomStep(2) sends editor.close, rewrites the seed key to 150, then sends editor.open and window.info', async () => {
    const { host, core } = await openSession({ seeds: [ZOOM_SEED], zoomSeed: ZOOM });
    const presentation = createHostPresentationAdapter(host, ZOOM);
    const seedFile = path.join(host.presentation.sessionDir, ...ZOOM.relativePath.split('/'));
    const seedNow = (): Record<string, unknown> => JSON.parse(fs.readFileSync(seedFile, 'utf8')) as Record<string, unknown>;

    // What the seed holds at the moment the host receives each request.
    const seen: string[] = [];
    core.on('editor.close', () => {
      seen.push(`editor.close ${String(seedNow()[ZOOM.key])}`);
      return 'auto';
    });
    core.on('editor.open', () => {
      seen.push(`editor.open ${String(seedNow()[ZOOM.key])}`);
      return 'auto';
    });
    core.on('window.info', (_params, id) => {
      seen.push('window.info');
      core.reply(id, INFO_AT_150);
    });

    await presentation.openEditor('krate-demo-zoom-test');
    expect(seen).toEqual(['editor.open 100']);

    const before = core.received.length;
    const info = await presentation.setZoomStep(2);
    expect(core.received.slice(before).map((r) => r.method)).toEqual(['editor.close', 'editor.open', 'window.info']);
    expect(seen.slice(1)).toEqual(['editor.close 100', 'editor.open 150', 'window.info']);
    expect(info).toEqual(INFO_AT_150);
    expect(seedNow()).toEqual({ zoom_percent: 150, kept: 'unchanged' });
  });
});
