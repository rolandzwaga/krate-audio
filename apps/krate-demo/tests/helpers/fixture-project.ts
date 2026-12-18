// The fixture project every staleness, record and trace test starts from (plan section 7 "Helpers"; tasks.md T004):
// stub VST3 roots, two bundle directories, a project initialised on A.vst3, a two-segment demo.json, every artifact
// file with bytes distinct per (kind, key), and by default every kind recorded in dependency order. Paths come from
// this helper's OWN copy of the FR-020 table, never from the code under test. Phase 6 (specs/krate-demo-phase6/tasks.md
// T026): plugin-metadata.json is a schema-valid snapshot whose `build` equals plugin-build.json, as recording needs.

import * as fs from 'node:fs';
import * as path from 'node:path';

import type { Snapshot } from '../../src/metadata/types.ts';
import { canonicalJson } from '../../src/project/canonical.ts';
import { createProject } from '../../src/project/index.ts';
import type { ArtifactEntry, ArtifactKind, ArtifactRef, ProjectManager } from '../../src/project/index.ts';
import { withEnv } from './cli.ts';
import { minimalSnapshot } from './metadata-fixtures.ts';
import { stubVst3Roots } from './vst3-stubs.ts';

/** FR-020, copied by hand (spec.md FR-020, plan section 3.2.1); `<key>` is the entry's key. */
const FIXTURE_PATHS: Readonly<Record<ArtifactKind, string>> = {
  'demo-file': 'demo.json',
  'plugin-metadata': 'metadata/plugin-metadata.json',
  'plugin-build': 'metadata/plugin-build.json',
  'validation-report': 'validation/validation-report.json',
  'execution-log': 'execution/segments/<key>/execution-log.json',
  'screen-recording': 'media/segments/<key>/screen-recording.mkv',
  'plugin-audio': 'media/segments/<key>/plugin-audio.wav',
  'voice-audio': 'voice/<key>.wav',
  'narration-track': 'media/narration.wav',
  subtitles: 'media/subtitles.srt',
  'assembly-config': 'render/assembly.json',
  'final-video': 'render/final-demo.mp4',
};

/** Every entry of the fixture, in dependency order (16 entries). */
export const RECORD_ORDER: readonly ArtifactRef[] = [
  { kind: 'demo-file' },
  { kind: 'plugin-build' },
  { kind: 'plugin-metadata' },
  { kind: 'validation-report' },
  ...['s1', 's2'].flatMap((key): ArtifactRef[] => [
    { kind: 'execution-log', key },
    { kind: 'screen-recording', key },
    { kind: 'plugin-audio', key },
  ]),
  { kind: 'voice-audio', key: 'n1' },
  { kind: 'voice-audio', key: 'n2' },
  { kind: 'narration-track' },
  { kind: 'subtitles' },
  { kind: 'assembly-config' },
  { kind: 'final-video' },
];

const ROOT_KINDS: readonly ArtifactKind[] = ['demo-file', 'plugin-build', 'plugin-metadata'];

export interface FixtureAction {
  atMs: number;
  set: string;
  value: number;
}
export interface FixtureSegment {
  id: string;
  title: string;
  startTimeMs: number;
  actions: FixtureAction[];
}
export interface FixtureNarration {
  id: string;
  demoSegmentId: string;
  text: string;
}
export interface FixtureDemo {
  title: string;
  segments: FixtureSegment[];
  narration: FixtureNarration[];
  provenance?: Readonly<Record<string, unknown>>;
}

export interface FixtureOptions {
  readonly provenance?: Readonly<Record<string, unknown>>;
  /** Which entries are recorded: every one (default), the three roots, or none. */
  readonly record?: 'all' | 'roots' | 'none';
  /** Changes the fixture snapshot before it is written and recorded (default: `minimalSnapshot()` as it is). */
  readonly snapshot?: (snapshot: Snapshot) => Snapshot;
}

export interface FixtureProject {
  readonly root: string;
  /** The project directory, `<root>/project`. */
  readonly dir: string;
  /** The real path of `<root>/bundles/A.vst3`, the project's plugin. */
  readonly module: string;
  /** process.env with the stub VST3 roots. */
  readonly env: NodeJS.ProcessEnv;
  readonly pm: ProjectManager;
  /** A deep copy of the fixture demo document. */
  readonly demo: () => FixtureDemo;
  /** Writes demo.json as `JSON.stringify(doc, null, indent) + '\n'`. */
  readonly writeDemo: (doc: unknown, indent?: number) => void;
  /**
   * A fresh copy of the snapshot the fixture wrote: `minimalSnapshot()` whose `build` equals the fixture's
   * plugin-build.json, changed by `FixtureOptions.snapshot` when given.
   */
  readonly snapshot: () => Snapshot;
  /** Writes metadata/plugin-metadata.json as the generator writes a snapshot: canonical JSON and a final newline. */
  readonly writeSnapshot: (value: unknown) => void;
  /** The FR-020 path, project-relative with forward slashes; a keyed kind needs its key. */
  readonly pathOf: (kind: ArtifactKind, key?: string) => string;
  readonly absPathOf: (kind: ArtifactKind, key?: string) => string;
  readonly writeArtifact: (kind: ArtifactKind, key: string | undefined, bytes: string | Uint8Array) => void;
  /** Records the entry at its FR-020 path through the project manager. */
  readonly record: (kind: ArtifactKind, key?: string) => Promise<ArtifactEntry>;
  /** Records RECORD_ORDER in order. */
  readonly recordAll: () => Promise<void>;
  /** The bytes of project.json now. */
  readonly manifestBytes: () => Buffer;
}

function fixtureDemo(provenance: Readonly<Record<string, unknown>> | undefined): FixtureDemo {
  return {
    title: 'Fixture demo',
    segments: [
      { id: 's1', title: 'Opening', startTimeMs: 0, actions: [{ atMs: 0, set: 'p.level', value: 0.25 }] },
      { id: 's2', title: 'Second', startTimeMs: 12000, actions: [{ atMs: 0, set: 'p.level', value: 0.75 }] },
    ],
    narration: [
      { id: 'n1', demoSegmentId: 's1', text: 'First sentence.' },
      { id: 'n2', demoSegmentId: 's2', text: 'Second sentence.' },
    ],
    ...(provenance === undefined ? {} : { provenance }),
  };
}

function fixturePath(kind: ArtifactKind, key: string | undefined): string {
  const template = FIXTURE_PATHS[kind];
  if (!template.includes('<key>')) return template;
  if (key === undefined) throw new Error(`fixture: ${kind} is keyed, pathOf needs a key`);
  return template.replace('<key>', key);
}

/** The plugin-build.json values every fixture records (its `module` is the fixture's bundle A). */
function fixtureBuild(module: string): Snapshot['build'] {
  return { module, pluginVersion: '1.0.0', bundleSha256: '1'.repeat(64) };
}

/**
 * The fixture snapshot (Phase 6 tasks.md T026): schema-valid, its `build` equal to plugin-build.json member for member,
 * so recording plugin-metadata passes the record check (plan PD8).
 */
function fixtureSnapshot(module: string): Snapshot {
  return minimalSnapshot({ build: fixtureBuild(module) });
}

/** `serializeSnapshot`'s shape (plan 3.15), written here with canonical.ts so the helper needs no snapshot.ts. */
function snapshotBytes(value: unknown): string {
  return `${canonicalJson(value)}\n`;
}

/** Every hash is a repeated digit (no 32-hex run: the v0 scan, FR-012); the snapshot's class ID is not a v0 UUID. */
function defaultBytes(kind: ArtifactKind, key: string | undefined, module: string, snapshot: Snapshot): string {
  switch (kind) {
    case 'plugin-build':
      return `${JSON.stringify({ schemaVersion: 1, ...fixtureBuild(module) }, null, 2)}\n`;
    case 'plugin-metadata':
      return snapshotBytes(snapshot);
    case 'validation-report':
      return '{"verdict":"pass"}';
    default:
      return key === undefined ? `${kind}\n` : `${kind} ${key}\n`;
  }
}

export async function buildFixtureProject(root: string, options: FixtureOptions = {}): Promise<FixtureProject> {
  const { overrides } = stubVst3Roots(root);
  const env = withEnv(process.env, overrides);
  const bundleA = path.join(root, 'bundles', 'A.vst3');
  fs.mkdirSync(bundleA, { recursive: true });
  fs.mkdirSync(path.join(root, 'bundles', 'B.vst3'), { recursive: true });
  const module = fs.realpathSync.native(bundleA);
  const dir = path.join(root, 'project');
  const pm = await createProject(dir, bundleA, { env });

  const doc = fixtureDemo(options.provenance);
  const pathOf = (kind: ArtifactKind, key?: string): string => fixturePath(kind, key);
  const absPathOf = (kind: ArtifactKind, key?: string): string => path.join(dir, ...fixturePath(kind, key).split('/'));
  const writeArtifact = (kind: ArtifactKind, key: string | undefined, bytes: string | Uint8Array): void => {
    const file = absPathOf(kind, key);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, bytes);
  };
  const writeDemo = (value: unknown, indent = 2): void => {
    writeArtifact('demo-file', undefined, `${JSON.stringify(value, null, indent)}\n`);
  };
  const writeSnapshot = (value: unknown): void => {
    writeArtifact('plugin-metadata', undefined, snapshotBytes(value));
  };
  const record = (kind: ArtifactKind, key?: string): Promise<ArtifactEntry> => {
    const at = fixturePath(kind, key);
    return pm.record(key === undefined ? { kind, path: at } : { kind, key, path: at });
  };
  const recordAll = async (): Promise<void> => {
    for (const ref of RECORD_ORDER) await record(ref.kind, ref.key);
  };

  const snapshot = (): Snapshot => (options.snapshot ?? ((s: Snapshot): Snapshot => s))(fixtureSnapshot(module));

  writeDemo(doc);
  for (const ref of RECORD_ORDER) {
    if (ref.kind === 'demo-file') continue;
    writeArtifact(ref.kind, ref.key, defaultBytes(ref.kind, ref.key, module, snapshot()));
  }

  const mode = options.record ?? 'all';
  if (mode === 'all') await recordAll();
  if (mode === 'roots') {
    for (const kind of ROOT_KINDS) await record(kind);
  }

  return {
    root,
    dir,
    module,
    env,
    pm,
    demo: () => structuredClone(doc),
    writeDemo,
    snapshot,
    writeSnapshot,
    pathOf,
    absPathOf,
    writeArtifact,
    record,
    recordAll,
    manifestBytes: () => fs.readFileSync(path.join(dir, 'project.json')),
  };
}
