// The engine tests' project (specs/krate-demo-phase10/plan.md section 7.1 row `engine-project.ts`; tasks.md T019): a
// project initialised on a stub bundle, its plugin-build and plugin-metadata recorded current (as `buildFixtureProject`,
// tests/helpers/fixture-project.ts, does), the Profundum snapshot copy by default with its `build` pointing at the stub
// bundle, demo.json, an optional run-configuration.json and a stub krate_demo_host.exe. Nothing is written outside
// `root`; the VST3 roots in `env` are the stubs of `stubVst3Roots(root)`. demo.json is written, never recorded: the
// engine's validation records it.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { bundleSha256 } from '../../src/metadata/bundle-hash.ts';
import { readSnapshot, serializeSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { createProject } from '../../src/project/index.ts';
import type { ProjectManager } from '../../src/project/index.ts';
import { withEnv } from './cli.ts';
import { stubVst3Roots } from './vst3-stubs.ts';

const PROFUNDUM_SNAPSHOT = fileURLToPath(new URL('../fixtures/demo-files/profundum/plugin-metadata.json',
  import.meta.url));

/** The FR-020 paths of the three inputs, copied by hand (as fixture-project.ts does), and the run configuration's. */
const DEMO_PATH = 'demo.json';
const SNAPSHOT_PATH = 'metadata/plugin-metadata.json';
const BUILD_PATH = 'metadata/plugin-build.json';
const RUN_CONFIGURATION_PATH = 'run-configuration.json';

export interface EngineProjectOptions {
  /** demo.json: a string or bytes written as given, anything else as `JSON.stringify(doc, null, 2) + '\n'`. */
  readonly demo: unknown;
  /** Default: the Profundum snapshot copy. Its `build` is always replaced by the stub bundle's. */
  readonly snapshot?: Snapshot;
  /** run-configuration.json at the project root, written as `demo` is; absent when not given. */
  readonly runConfiguration?: unknown;
  /** The stub bundle's files, relative paths with '/' (default: one stub module file). */
  readonly bundle?: Readonly<Record<string, string | Uint8Array>>;
}

export interface EngineProject {
  readonly root: string;
  /** The project directory, `<root>/project`. */
  readonly dir: string;
  /** The real path of the stub bundle `<root>/bundles/<plugin name>.vst3`, the project's plugin. */
  readonly module: string;
  /** A stub `<root>/host/krate_demo_host.exe`: only a fake launcher ever "starts" it. */
  readonly hostExe: string;
  /** process.env with the stub VST3 roots. */
  readonly env: NodeJS.ProcessEnv;
  readonly pm: ProjectManager;
  /** The snapshot as written (its `build` the stub bundle's). */
  readonly snapshot: Snapshot;
  /** Absolute paths; `runConfiguration` is null when none was written. */
  readonly paths: {
    readonly demo: string;
    readonly snapshot: string;
    readonly pluginBuild: string;
    readonly runConfiguration: string | null;
  };
}

function fileBytes(value: unknown): string | Uint8Array {
  return typeof value === 'string' || value instanceof Uint8Array ? value : `${JSON.stringify(value, null, 2)}\n`;
}

function writeFile(file: string, bytes: string | Uint8Array): void {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, bytes);
}

export async function buildEngineProject(root: string, options: EngineProjectOptions): Promise<EngineProject> {
  const env = withEnv(process.env, stubVst3Roots(root).overrides);
  const base = options.snapshot ?? readSnapshot(PROFUNDUM_SNAPSHOT);

  const bundleDir = path.join(root, 'bundles', `${base.plugin.name}.vst3`);
  const bundleFiles = options.bundle ?? {
    [`Contents/x86_64-win/${base.plugin.name}.vst3`]: 'stub bundle: never loaded (a fake launcher starts no host)\n',
  };
  fs.mkdirSync(bundleDir, { recursive: true });
  for (const [relative, bytes] of Object.entries(bundleFiles)) writeFile(path.join(bundleDir, ...relative.split('/')), bytes);
  const module = fs.realpathSync.native(bundleDir);

  const hostExe = path.join(root, 'host', 'krate_demo_host.exe');
  writeFile(hostExe, 'not a real host: the fake launcher never starts it\n');

  const dir = path.join(root, 'project');
  const pm = await createProject(dir, bundleDir, { env });
  const inProject = (relative: string): string => path.join(dir, ...relative.split('/'));

  const build = { module, pluginVersion: base.build.pluginVersion, bundleSha256: bundleSha256(module) };
  const snapshot: Snapshot = { ...base, build };
  const paths = {
    demo: inProject(DEMO_PATH),
    snapshot: inProject(SNAPSHOT_PATH),
    pluginBuild: inProject(BUILD_PATH),
    runConfiguration: options.runConfiguration === undefined ? null : inProject(RUN_CONFIGURATION_PATH),
  };
  writeFile(paths.pluginBuild, `${JSON.stringify({ schemaVersion: 1, ...build }, null, 2)}\n`);
  writeFile(paths.snapshot, serializeSnapshot(snapshot));
  writeFile(paths.demo, fileBytes(options.demo));
  if (paths.runConfiguration !== null) writeFile(paths.runConfiguration, fileBytes(options.runConfiguration));

  // plugin-build first: recording plugin-metadata checks its `build` against the recorded plugin-build (PD8).
  await pm.record({ kind: 'plugin-build', path: BUILD_PATH });
  await pm.record({ kind: 'plugin-metadata', path: SNAPSHOT_PATH });

  return { root, dir, module, hostExe, env, pm, snapshot, paths };
}
