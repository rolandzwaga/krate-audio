// FR-002, FR-037, SC-003 (types and view), SC-017 (types and fake-host check): the two views of a snapshot
// (specs/krate-demo-phase6/plan.md section 3.13 and section 7.2 row `metadata-views.test.ts`; tasks.md T023). The
// authoring view validates on its own; the adapter maps are Phase 5's `ParameterIdMap` / `PresetPathMap` and open a
// fake-host session without `ParameterMapMismatch` (Phase 5 FR-102); no exported authoring type has a `vstId`, an
// `index` (outside `ParameterValue`) or a `path` member.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, expectTypeOf, it, vi } from 'vitest';

import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, HostSessionOptions } from '../../src/host/index.ts';
import { MetadataError } from '../../src/metadata/errors.ts';
import type {
  AdapterView,
  AuthoringView,
  DemoFeature,
  DemoPage,
  DemoParameter,
  DemoPattern,
  DemoPreset,
  DemoScenarioHint,
  ParameterValue,
  Snapshot,
} from '../../src/metadata/types.ts';
import { adapterMaps, authoringView } from '../../src/metadata/views.ts';
import { FakeHostCore } from '../helpers/fake-host-core.ts';
import { fakeLauncher } from '../helpers/fake-host-process.ts';
import { fixtureDump, minimalSnapshot } from '../helpers/metadata-fixtures.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

/**
 * Every member name reachable from `T` through objects and arrays. A `ParameterValue` contributes its members except
 * `index`, the step number the authoring view keeps by design (plan section 3.4, PD16).
 */
type DeepKeys<T> = T extends ParameterValue
  ? Exclude<keyof T, 'index'>
  : T extends readonly (infer U)[]
    ? DeepKeys<U>
    : T extends object
      ? { [K in keyof T]-?: K | DeepKeys<T[K]> }[keyof T]
      : never;

type Forbidden = 'vstId' | 'index' | 'path';

const PRESET_PATH = 'C:\\KrateDemo\\fixture-presets\\Warm.vstpreset';

/** `minimalSnapshot()` with a second parameter and one preset in the adapter view. */
function twoParameterSnapshot(): Snapshot {
  const base = minimalSnapshot();
  return {
    ...base,
    adapter: {
      parameters: [
        { semanticId: 'output.gain', vstId: 0, title: 'Gain' },
        { semanticId: 'output.bypass', vstId: 1, title: 'Bypass' },
      ],
      presets: [{ presetId: 'preset.warm', path: PRESET_PATH, sha256: 'c'.repeat(64) }],
    },
  };
}

describe('authoringView (FR-002, FR-037, SC-003)', () => {
  it('authoringView validates on its own', () => {
    const snapshot = minimalSnapshot();
    expect(authoringView(snapshot)).toBe(snapshot.authoring);
  });

  it('a snapshot whose authoring was corrupted throws snapshot_invalid', () => {
    const base = minimalSnapshot();
    const [gain] = base.authoring.parameters;
    if (gain === undefined) throw new Error('minimalSnapshot has no parameter');
    // A VST ID planted in an authoring parameter: the authoring view's schema has no member for it (FR-002).
    const corrupted = {
      ...base,
      authoring: { ...base.authoring, parameters: [{ ...gain, vstId: 0 }] },
    } as unknown as Snapshot;
    let thrown: unknown;
    try {
      authoringView(corrupted);
    } catch (error) {
      thrown = error;
    }
    expect(thrown).toBeInstanceOf(MetadataError);
    expect(thrown).toMatchObject({ name_: 'snapshot_invalid' });
    expect((thrown as MetadataError).message).toContain('additionalProperties');
    expect((thrown as MetadataError).message).toContain('/parameters/0');

    // A missing required member is refused too.
    const missing = { ...base, authoring: { ...base.authoring, presets: undefined } } as unknown as Snapshot;
    expect(() => authoringView(missing)).toThrow(MetadataError);
  });
});

describe('adapterMaps (FR-037, SC-017)', () => {
  it('adapterMaps typecheck as HostSessionOptions maps', () => {
    expectTypeOf<ReturnType<typeof adapterMaps>['parameterMap']>().toEqualTypeOf<HostSessionOptions['parameterMap']>();
    expectTypeOf<ReturnType<typeof adapterMaps>['presetMap']>().toEqualTypeOf<HostSessionOptions['presetMap']>();
  });

  it('maps each adapter parameter to {semanticId, vstId} and each preset to {presetId, path}, nothing else', () => {
    const maps = adapterMaps(twoParameterSnapshot());
    // `title` is never passed to the host map, nor `sha256` to the preset map (plan section 3.13).
    expect(maps.parameterMap).toStrictEqual({
      entries: [
        { semanticId: 'output.gain', vstId: 0 },
        { semanticId: 'output.bypass', vstId: 1 },
      ],
    });
    expect(maps.presetMap).toStrictEqual({ entries: [{ presetId: 'preset.warm', path: PRESET_PATH }] });
  });

  describe('fed to a fake-host session (Phase 5 FR-102)', () => {
    const temp = useTempDir('krate-demo-p6-views-');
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

    function makeDir(dir: string): string {
      fs.mkdirSync(dir, { recursive: true });
      return dir;
    }

    /** Opens a session on a fake host whose `plugin.listParameters` reply is the fixture dump (VST IDs 0 and 1). */
    async function openWith(snapshot: Snapshot): Promise<HostAdapter> {
      const stubs = stubVst3Roots(temp.path);
      const hostExe = path.join(makeDir(path.join(temp.path, 'bin')), 'krate_demo_host.exe');
      fs.writeFileSync(hostExe, 'stand-in bytes: the launcher is a fake\n');
      const fake = fakeLauncher(() => new FakeHostCore({ dump: fixtureDump() }));
      const { parameterMap, presetMap } = adapterMaps(snapshot);
      const host = await openHostSession({
        hostExe,
        modulePath: makeDir(path.join(temp.path, 'build', 'Fixture.vst3')),
        parameterMap,
        presetMap,
        recordDir: makeDir(path.join(temp.path, 'record')),
        workDir: makeDir(path.join(temp.path, 'work')),
        launcher: fake.launcher,
        env: { ...stubs.overrides },
      });
      close = () => host.shutdown();
      return host;
    }

    it('the maps open without ParameterMapMismatch and resolve the semantic IDs', async () => {
      const host = await openWith(twoParameterSnapshot());
      await expect(host.getParameter('output.gain')).resolves.toBeTypeOf('number');
      await expect(host.getParameter('output.bypass')).resolves.toBeTypeOf('number');
    });

    it('a mapped ID the dump lacks is refused with ParameterMapMismatch (the check is live)', async () => {
      const base = twoParameterSnapshot();
      const stale: Snapshot = {
        ...base,
        adapter: { ...base.adapter, parameters: [...base.adapter.parameters, { semanticId: 'output.gone', vstId: 9, title: 'Gone' }] },
      };
      await expect(openWith(stale)).rejects.toMatchObject({ name_: 'ParameterMapMismatch' });
    });
  });
});

describe('authoring types (FR-002, SC-003)', () => {
  it('exported authoring types have no vstId, index (outside ParameterValue) or path', () => {
    expectTypeOf<Extract<DeepKeys<DemoParameter>, Forbidden>>().toBeNever();
    expectTypeOf<Extract<DeepKeys<DemoPage>, Forbidden>>().toBeNever();
    expectTypeOf<Extract<DeepKeys<DemoFeature>, Forbidden>>().toBeNever();
    expectTypeOf<Extract<DeepKeys<DemoPreset>, Forbidden>>().toBeNever();
    expectTypeOf<Extract<DeepKeys<DemoScenarioHint>, Forbidden>>().toBeNever();
    expectTypeOf<Extract<DeepKeys<DemoPattern>, Forbidden>>().toBeNever();
    expectTypeOf<Extract<DeepKeys<AuthoringView>, Forbidden>>().toBeNever();
    expectTypeOf<ReturnType<typeof authoringView>>().toEqualTypeOf<AuthoringView>();
  });

  it('the key walk is not vacuous: it reaches nested members and finds the adapter view\'s vstId and path', () => {
    expectTypeOf<'normalizedValue'>().toExtend<DeepKeys<AuthoringView>>();
    expectTypeOf<'displayFormat'>().toExtend<DeepKeys<AuthoringView>>();
    expectTypeOf<'timeMs'>().toExtend<DeepKeys<AuthoringView>>();
    expectTypeOf<Extract<DeepKeys<AdapterView>, Forbidden>>().toEqualTypeOf<'vstId' | 'path'>();
    // `index` is excluded only inside `ParameterValue`: the same member anywhere else is found.
    expectTypeOf<Extract<DeepKeys<{ readonly a: readonly { readonly index: number }[] }>, Forbidden>>().toEqualTypeOf<'index'>();
  });
});
