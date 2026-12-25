// The metadata catalog's shared test inputs (specs/krate-demo-phase6/tasks.md T003, plan section 7): dump entries,
// the fixture plugin's sidecar and dump, preset files with a chosen header, and snapshots. The exports are frozen after
// T003 (tasks.md rule 7); a later task may correct a body, never a signature.

import * as fs from 'node:fs';
import * as path from 'node:path';

import type { ParameterDumpEntry, VstParamId } from '../../src/host/types.ts';
import type { DisplayPoint, Sidecar, Snapshot } from '../../src/metadata/types.ts';

/** `ParameterInfo::kCanAutomate` and `kIsBypass` (extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:75, :102). */
const K_CAN_AUTOMATE = 1 << 0;
const K_IS_BYPASS = 1 << 16;

/** The fixture plugin's processor class ID (apps/krate-demo/fixture-plugin/src/fixture_ids.h:19). */
const FIXTURE_CLASS_ID = 'E6E4FE57C136AA06A827A45704697E0B';

/**
 * A complete `plugin.listParameters` entry (src/host/types.ts:121-142) with continuous defaults: `stepCount` 0,
 * default and value 0.5, no unit, automatable, not read-only, hidden or a list, and no `valueStrings` (the protocol
 * schema allows the member only with 2 to 257 names, plugin-listParameters.schema.json:76). `index` defaults to `id`,
 * `shortTitle` to `title`.
 */
export function dumpEntry(
  overrides: Omit<Partial<ParameterDumpEntry>, 'id' | 'title'> & { id: number; title: string },
): ParameterDumpEntry {
  const { id, ...rest } = overrides;
  return {
    index: id,
    shortTitle: overrides.title,
    units: '',
    stepCount: 0,
    defaultNormalizedValue: 0.5,
    unitId: 0,
    flags: K_CAN_AUTOMATE,
    canAutomate: true,
    isReadOnly: false,
    isWrapAround: false,
    isList: false,
    isHidden: false,
    isProgramChange: false,
    isBypass: false,
    value: 0.5,
    valueString: '0.5',
    ...rest,
    id: id as VstParamId,
  };
}

/**
 * The fixture plugin's sidecar: `output.gain` (VST ID 0) and `output.bypass` (VST ID 1), titled as the fixture's
 * controller registers them (FixtureController::initialize); two pages, named by the fixture's two tabs, the first with
 * both parameters (specs/krate-demo-phase12 FR-059); one feature relating both; no preset, no hint. Every entry that carries a description carries one anchor.
 */
export function fixtureSidecar(): Sidecar {
  return {
    schemaVersion: 1,
    plugin: { id: 'fixture', classId: FIXTURE_CLASS_ID },
    presetRoot: 'fixture-presets',
    parameters: [
      {
        id: 'output.gain',
        vstId: 0,
        title: 'Gain',
        description: 'The output level of the fixture.',
        page: 'main.controls_tab',
        documentationSectionIds: ['output-gain'],
      },
      {
        id: 'output.bypass',
        vstId: 1,
        title: 'Bypass',
        description: 'Passes the input through unchanged.',
        page: 'main.controls_tab',
        documentationSectionIds: ['output-bypass'],
      },
    ],
    pages: [
      {
        id: 'main.controls_tab',
        name: 'Controls',
        parameterIds: ['output.gain', 'output.bypass'],
        description: 'The gain and bypass controls.',
        documentationSectionIds: ['controls-page'],
      },
      {
        id: 'main.about_tab',
        name: 'About',
        parameterIds: [],
        description: 'Text about the fixture. It has no parameter.',
        documentationSectionIds: ['about-page'],
      },
    ],
    features: [
      {
        id: 'feature.output',
        name: 'Output',
        description: 'Sets the output level or bypasses the fixture.',
        relatedParameterIds: ['output.gain', 'output.bypass'],
        relatedPageIds: ['main.controls_tab'],
        documentationSectionIds: ['output'],
      },
    ],
    presets: [],
    scenarioHints: [],
  };
}

/**
 * The dump matching `fixtureSidecar()`: Gain continuous; Bypass a 1-step bypass parameter with the two names the SDK
 * gives it (`kCanAutomate | kIsBypass`, fixture_controller.cpp:236-237).
 */
export function fixtureDump(): ParameterDumpEntry[] {
  return [
    dumpEntry({ id: 0, title: 'Gain' }),
    dumpEntry({
      id: 1,
      title: 'Bypass',
      stepCount: 1,
      defaultNormalizedValue: 0,
      flags: K_CAN_AUTOMATE | K_IS_BYPASS,
      isBypass: true,
      value: 0,
      valueString: 'Off',
      valueStrings: ['Off', 'On'],
    }),
  ];
}

/**
 * A `.vstpreset` file's bytes: the header of extern/vst3sdk/public.sdk/source/vst/vstpresetfile.h:30-40 ('VST3', int32
 * LE version, 32 ASCII class ID bytes, int64 LE chunk-list offset) followed by zero padding to `size`. Defaults:
 * version 1 (`kFormatVersion`, vstpresetfile.cpp:37), offset 48 (the header's end), size 64. A `size` below 48 cuts the
 * header; a class ID longer than 32 characters is cut, a shorter one zero-padded.
 */
export function presetBytes(
  classId: string,
  options?: { version?: number; chunkListOffset?: bigint; size?: number },
): Uint8Array {
  const size = options?.size ?? 64;
  const header = Buffer.alloc(Math.max(48, size));
  header.write('VST3', 0, 'ascii');
  header.writeInt32LE(options?.version ?? 1, 4);
  header.write(classId.slice(0, 32), 8, 'ascii');
  header.writeBigInt64LE(options?.chunkListOffset ?? 48n, 40);
  return new Uint8Array(header.subarray(0, size));
}

/** The fixture Gain's 11-point table (`TABLE_POINTS`, plan section 3.12): '0.0' to '1.0'. */
function gainTable(): DisplayPoint[] {
  return Array.from({ length: 11 }, (_, i) => ({ normalizedValue: i / 10, display: (i / 10).toFixed(1) }));
}

/**
 * A schema-valid snapshot with one parameter (`output.gain`, VST ID 0, an 11-point display table), no preset, page,
 * feature, hint or pattern. `overrides` replaces top-level members whole.
 */
export function minimalSnapshot(overrides?: Partial<Snapshot>): Snapshot {
  const plugin = {
    id: 'fixture',
    name: 'KrateDemoFixture',
    vendor: 'Krate Audio',
    category: 'Audio Module Class',
    classId: FIXTURE_CLASS_ID,
    version: '0.1.0',
  };
  const base: Snapshot = {
    schemaVersion: 1,
    generatedBy: { name: 'krate-demo', version: '0.1.0' },
    plugin,
    build: {
      module: 'C:\\KrateDemo\\KrateDemoFixture.vst3',
      pluginVersion: '0.1.0',
      bundleSha256: 'a'.repeat(64),
    },
    sources: { sidecarSha256: 'b'.repeat(64), patterns: [] },
    authoring: {
      plugin: { id: plugin.id, name: plugin.name, vendor: plugin.vendor, version: plugin.version },
      parameters: [
        {
          id: 'output.gain',
          name: 'Gain',
          description: 'The output level of the fixture.',
          type: 'continuous',
          normalizedRange: [0, 1],
          defaultNormalizedValue: 0.5,
          displayUnit: '',
          displayFormat: { kind: 'table', default: '0.5', points: gainTable() },
          isAutomatable: true,
          isReadOnly: false,
        },
      ],
      pages: [],
      features: [],
      presets: [],
      scenarioHints: [],
      patterns: [],
    },
    adapter: { parameters: [{ semanticId: 'output.gain', vstId: 0, title: 'Gain' }], presets: [] },
    patterns: [],
  };
  return { ...base, ...overrides };
}

/** Two snapshots for a diff: `old` is `minimalSnapshot()`, `next` is `change` applied to a separate copy of it. */
export function snapshotPair(change: (s: Snapshot) => Snapshot): { old: Snapshot; next: Snapshot } {
  return { old: minimalSnapshot(), next: change(minimalSnapshot()) };
}

/** Writes `value` as indented JSON with a trailing newline, creating the parent directories. */
export function writeJsonFile(file: string, value: unknown): void {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, `${JSON.stringify(value, null, 2)}\n`);
}
