// The real metadata generator on Seraphis (specs/krate-demo-phase18/spec.md FR-009, SC-017; plan.md section 7.5; tasks.md
// T026). Model: metadata-profundum.test.ts.
//
// OPT-IN: collected only by vitest.host.config.ts (`npm run test:host -- tests/host-real/metadata-seraphis.test.ts`), never
// by the gate. Run by lane M18 (specs/krate-demo-phase18/evidence/lane-m18.mjs) and by CI `native-windows`.
// KRATE_DEMO_SERAPHIS_VST3 points at a build-tree bundle: a path that is not below the repository's build/ is refused at
// collection, before any host starts. Everything written lies in the per-test directory of `useRealHostTempDir`.
//
// The generated snapshot is compared with the committed one, tests/fixtures/demo-files/seraphis/plugin-metadata.json. Four
// things are left out of both: `build`, `generatedBy`, the plugin's version, and the machine's part of each preset path. The
// version is compared with plugins/seraphis/version.json instead, so a release does not make the committed snapshot out of date.
// The part of a preset path below the plugin's preset folder is compared. A difference means that the committed snapshot is out of date: run lane
// M18's snapshot step again, never edit the file.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

import { spawnHost } from '../../src/host/launcher.ts';
import type { HostLauncher } from '../../src/host/launcher.ts';
import type { SeedFile } from '../../src/host/types.ts';
import { createMetadataProvider, MetadataError } from '../../src/metadata/index.ts';
import type { GenerateOptions, GenerateResult, Snapshot } from '../../src/metadata/index.ts';
import { DEFAULT_PATTERN_DIR } from '../../src/metadata/patterns.ts';
import { requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const SIDECAR = path.join(REPO_ROOT, 'plugins', 'seraphis', 'demo', 'metadata.json');
const VERSION_FILE = path.join(REPO_ROOT, 'plugins', 'seraphis', 'version.json');
const COMMITTED_SNAPSHOT = fileURLToPath(new URL('../fixtures/demo-files/seraphis/plugin-metadata.json', import.meta.url));

const ENV = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_SERAPHIS_VST3']);
const HOST_EXE = envValue('KRATE_DEMO_HOST_EXE');
const SERAPHIS_VST3 = belowBuild('KRATE_DEMO_SERAPHIS_VST3');

const PARAMETER_COUNT = 107;
const PRESET_COUNT = 42;
const ELEMENT_COUNT = 245;

/** Seraphis's preset folder inside any checkout: what stands before it in a snapshot's preset path is the machine's. */
const PRESET_FOLDER = '/plugins/seraphis/resources/presets/';

/** Seraphis's update-check state, so that its UpdateChecker reads a fresh cooldown (update_checker.cpp `getStateFilePath`). */
const UPDATE_STATE_SEED: SeedFile = {
  relativePath: 'Krate Audio/Seraphis/update_state.json',
  content: '{"last_check_epoch": 0}\n',
  sessionStartKeys: ['last_check_epoch'],
};

/** The two host sessions of a generation (src/metadata/generate.ts): their folders below the work directory. */
const SESSIONS = ['dump', 'sampling'] as const;

const GENERATION_TIMEOUT_MS = 900_000;

function envValue(name: string): string {
  const value = ENV[name];
  if (value === undefined) throw new Error(`requireRealHostEnv returned no ${name}`);
  return value;
}

/** The variable's path; throws when it does not lie below the repository's build/ (never a system VST3 folder). */
function belowBuild(name: string): string {
  const buildDir = path.join(REPO_ROOT, 'build');
  const bundle = path.resolve(envValue(name));
  const rel = path.relative(buildDir, bundle);
  if (rel === '' || rel.split(path.sep)[0] === '..' || path.isAbsolute(rel)) {
    throw new Error(`${name} is ${bundle}: refused, the bundle must lie below ${buildDir}`);
  }
  return bundle;
}

/** The generation; a drift refusal fails the case with its findings listed. */
async function generateWithoutDrift(options: GenerateOptions): Promise<GenerateResult> {
  try {
    return await createMetadataProvider().generate(options);
  } catch (error: unknown) {
    if (error instanceof MetadataError && error.name_ === 'drift') expect(error.data, error.message).toEqual({ findings: [] });
    throw error;
  }
}

/** What one started host was given: its settings folder, and the update-check seed as it lay there at that moment. */
interface StartedHost {
  readonly settingsDir: string;
  readonly seed: unknown;
}

/** The real launcher, noting each host's settings folder before the host starts. */
function notingLauncher(started: StartedHost[]): HostLauncher {
  return (exe, args, env) => {
    const settingsDir = env.APPDATA ?? '';
    const seedFile = path.join(settingsDir, ...UPDATE_STATE_SEED.relativePath.split('/'));
    started.push({ settingsDir, seed: JSON.parse(fs.readFileSync(seedFile, 'utf8')) as unknown });
    return spawnHost(exe, args, env);
  };
}

/** A preset path from its category folder on, `/`-separated. */
function belowPresetFolder(presetPath: string): string {
  const portable = presetPath.replaceAll('\\', '/');
  const at = portable.lastIndexOf(PRESET_FOLDER);
  if (at === -1) throw new Error(`preset path ${presetPath} does not lie below ${PRESET_FOLDER}`);
  return portable.slice(at + PRESET_FOLDER.length);
}

/** The plugin's identity without its version. */
function withoutVersion(plugin: { readonly version: string }): Record<string, unknown> {
  const rest: Record<string, unknown> = { ...plugin };
  delete rest.version;
  return rest;
}

/** FR-009: the snapshot without `build`, `generatedBy`, the plugin's version and the machine's part of the preset paths. */
function comparable(snapshot: Snapshot): Record<string, unknown> {
  const rest: Record<string, unknown> = { ...snapshot };
  delete rest.build;
  delete rest.generatedBy;
  const presets = snapshot.adapter.presets.map((preset) => ({ ...preset, path: belowPresetFolder(preset.path) }));
  return {
    ...rest,
    plugin: withoutVersion(snapshot.plugin),
    authoring: { ...snapshot.authoring, plugin: withoutVersion(snapshot.authoring.plugin) },
    adapter: { ...snapshot.adapter, presets },
  };
}

describe('metadata generator on the real Seraphis (Phase 18 FR-009, SC-017)', () => {
  const temp = useRealHostTempDir();

  it('107 parameters, 42 presets, 245 elements, no drift, no warning, and the committed snapshot again', async () => {
    // Read first, so that a missing or invalid committed snapshot fails before the generation's minutes.
    const committed = createMetadataProvider().readSnapshot(COMMITTED_SNAPSHOT);

    const workDir = path.join(temp.path, 'generation');
    for (const session of SESSIONS) fs.mkdirSync(path.join(workDir, session), { recursive: true });
    const started: StartedHost[] = [];
    const { snapshot, warnings } = await generateWithoutDrift({
      hostExe: HOST_EXE,
      modulePath: SERAPHIS_VST3,
      sidecarPath: SIDECAR,
      patternDir: DEFAULT_PATTERN_DIR,
      workDir,
      seeds: [UPDATE_STATE_SEED],
      launcher: notingLauncher(started),
    });

    expect(warnings).toEqual([]);
    expect(snapshot.authoring.parameters).toHaveLength(PARAMETER_COUNT);
    expect(snapshot.adapter.parameters).toHaveLength(PARAMETER_COUNT);
    expect(snapshot.authoring.presets).toHaveLength(PRESET_COUNT);
    expect(snapshot.adapter.presets).toHaveLength(PRESET_COUNT);
    if (snapshot.presentation === undefined) throw new Error('the snapshot has no presentation schema');
    expect(snapshot.presentation.schema.elements).toHaveLength(ELEMENT_COUNT);

    // Each session had a settings folder of its own with the seed in it, and its plugin left the seed as it was.
    expect(started).toHaveLength(SESSIONS.length);
    expect(new Set(started.map((host) => host.settingsDir)).size).toBe(SESSIONS.length);
    SESSIONS.forEach((session, i) => {
      const record = JSON.parse(fs.readFileSync(path.join(workDir, session, 'host-session.json'), 'utf8')) as {
        readonly sessionStartEpochSeconds: number;
        readonly seeds: readonly { readonly relativePath: string; readonly sha256Before: string; readonly sha256After: string }[];
      };
      expect(path.basename(started[i]?.settingsDir ?? ''), session).toMatch(/^krate-demo-session-/);
      expect(started[i]?.seed, session).toEqual({ last_check_epoch: record.sessionStartEpochSeconds });
      expect(record.seeds.map((seed) => seed.relativePath), session).toEqual([UPDATE_STATE_SEED.relativePath]);
      for (const seed of record.seeds) expect(seed.sha256After, session).toBe(seed.sha256Before);
    });

    // The plugin reports the version of version.json and a build number.
    const { version } = JSON.parse(fs.readFileSync(VERSION_FILE, 'utf8')) as { readonly version: string };
    expect(snapshot.plugin.version).toBe(`${version}.1`);
    expect(snapshot.authoring.plugin.version).toBe(snapshot.plugin.version);

    expect(comparable(snapshot)).toEqual(comparable(committed));
  }, GENERATION_TIMEOUT_MS);
});
