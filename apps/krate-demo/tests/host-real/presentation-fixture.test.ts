// SC-019, first bullet: the engine's capture, reset and restore on the real fixture editor
// (specs/krate-demo-phase12/spec.md SC-019; plan.md section 3.13; tasks.md T065).
//
// OPT-IN, and no agent runs it: it opens a real editor window. Lane C12 runs it on the user's unlocked desktop with
// `npm run test:host -- presentation-fixture.test.ts` and KRATE_DEMO_HOST_EXE (the built krate_demo_host.exe),
// KRATE_DEMO_FIXTURE_VST3 (the fixture bundle in the build tree, never a system VST3 folder) and
// KRATE_DEMO_PRESENTATION_EDITOR=1. Every file it writes is in the per-test directory of `useRealHostTempDir`.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { afterEach, describe, expect, it } from 'vitest';

import type { CompiledSegment } from '../../src/engine/compile.ts';
import { resetAndRestore, runInitialSteps } from '../../src/engine/presentation.ts';
import type { PresentationIo } from '../../src/engine/presentation.ts';
import { systemClock } from '../../src/host/clock.ts';
import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, HostPresentationApi, PluginAnswer } from '../../src/host/index.ts';
import type { PresentationActionType, PresentationStateDocument } from '../../src/host/presentation-types.ts';
import { indexSchema } from '../../src/validator/presentation-state.ts';
import { fixtureParameterMap, requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const ENV = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_FIXTURE_VST3', 'KRATE_DEMO_PRESENTATION_EDITOR']);
if (ENV.KRATE_DEMO_PRESENTATION_EDITOR !== '1') {
  throw new Error('this case opens an editor window: it needs KRATE_DEMO_PRESENTATION_EDITOR=1');
}
const HOST_EXE = envValue('KRATE_DEMO_HOST_EXE');
const FIXTURE_VST3 = envValue('KRATE_DEMO_FIXTURE_VST3');

/** The elements of fixture_provider.cpp `kElements` this case changes. */
const CONTROLS_TAB = 'main.controls_tab';
const ABOUT_TAB = 'main.about_tab';
const TONE_PANEL = 'controls.tone_panel';

const ACTION_WAIT_MS = 5000;

/** A segment whose entry asks for no page and no panel. */
const SEGMENT: CompiledSegment = {
  id: 'round_trip', index: 0, startTimeMs: 0, actionCount: 0, durationMs: 1000, durationSamples: 48_000,
  entry: { parameters: [] }, transitions: [], spans: [], clears: [], midi: [], liveActions: [], markers: [],
  dry: { params: [], notes: [], controllers: [] },
};

function envValue(name: string): string {
  const value = ENV[name];
  if (value === undefined) throw new Error(`requireRealHostEnv returned no ${name}`);
  return value;
}

function valueOf<T>(answer: PluginAnswer<T>): T {
  if (!answer.ok) throw new Error(`the plugin refused: ${answer.error.code}: ${answer.error.message}`);
  return answer.value;
}

/** Performs one action and waits until the plugin has completed it. */
async function act(api: HostPresentationApi, elementId: string, action: PresentationActionType): Promise<void> {
  const { operationId } = valueOf(await api.performAction({ elementId, action }));
  expect(await api.waitForOperation(operationId, ACTION_WAIT_MS), `${action} ${elementId}`)
    .toMatchObject({ outcome: 'ended', record: { status: 'completed' } });
}

/** Every element's `selected` and `expanded`, which is what a restore brings back. */
function kept(state: PresentationStateDocument | null): Readonly<Record<string, unknown>> {
  if (state === null) throw new Error('there is no presentation state');
  return Object.fromEntries(
    Object.entries(state.state.elements).map(([id, { selected, expanded }]) => [id, { selected, expanded }]));
}

describe('the presentation state of the real fixture editor (opt-in)', () => {
  const temp = useRealHostTempDir();
  let open: HostAdapter | undefined;

  // Registered after the temp-dir hooks, so it runs before the directory is removed: no host outlives a failed case.
  afterEach(async () => {
    const left = open;
    open = undefined;
    // The host may have ended already; the case's own assertion is then the reported failure.
    await left?.shutdown().catch(() => undefined);
  });

  it('SC-019: the engine brings back the captured tab and panel, which a reset alone does not', async () => {
    const recordDir = path.join(temp.path, 'record');
    const workDir = path.join(temp.path, 'work');
    fs.mkdirSync(recordDir);
    fs.mkdirSync(workDir);
    const adapter = await openHostSession({
      hostExe: HOST_EXE, modulePath: FIXTURE_VST3, parameterMap: fixtureParameterMap(), presetMap: { entries: [] },
      recordDir, workDir,
    });
    open = adapter;
    await adapter.presentation.openEditor('krate-demo-presentation-fixture');

    const api = adapter.presentationApi;
    const schema = valueOf(await api.getSchema());
    const { pluginId, schemaRevision, schemaGeneration } = schema;
    const io: PresentationIo = {
      api, clock: systemClock, index: indexSchema(schema), identity: { pluginId, schemaRevision, schemaGeneration },
      sampleNow: async () => Number((await adapter.stats()).samples),
    };

    await act(api, TONE_PANEL, 'expand');
    await act(api, ABOUT_TAB, 'select');

    // The engine captures in its initial step `query_state`; its later steps already leave the default state.
    const initial = await runInitialSteps(io, SEGMENT);
    expect(initial.failure).toBeNull();
    const captured = initial.capturedState;
    const wanted = kept(captured);
    expect(wanted).toMatchObject({
      [CONTROLS_TAB]: { selected: false }, [ABOUT_TAB]: { selected: true }, [TONE_PANEL]: { expanded: true },
    });

    await act(api, CONTROLS_TAB, 'select');
    await act(api, TONE_PANEL, 'collapse');
    expect(kept(valueOf(await api.getState()))).toMatchObject({
      [CONTROLS_TAB]: { selected: true }, [ABOUT_TAB]: { selected: false }, [TONE_PANEL]: { expanded: false },
    });

    const restored = await resetAndRestore(io, captured);
    expect(restored.detail).toBeUndefined();
    expect(restored.result).toBe('ok');
    // Queried again, so that the engine's own comparison is not the only judge.
    expect(kept(valueOf(await api.getState()))).toEqual(wanted);

    // Negative control: with nothing to restore the engine only resets, and the same comparison fails.
    expect((await resetAndRestore(io, null)).result).toBe('ok');
    expect(kept(valueOf(await api.getState()))).not.toEqual(wanted);

    await adapter.presentation.closeEditor();
    open = undefined;
    expect((await adapter.shutdown()).outcome).toBe('stopped');
  });
});
