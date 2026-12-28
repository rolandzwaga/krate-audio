// The authoring tests' shared inputs (specs/krate-demo-phase8/tasks.md T015, correction 7; plan PD7 last bullet): the
// neutral example tree's root, a writer of tree copies with a chosen `pluginVersion`, omissions and additions, and the
// example `BuildPackInput`. The exports are frozen after T015; a later task may correct a body, never a signature.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import type { BuildPackInput } from '../../src/authoring/build-pack.ts';
import { examplePluginBuild, exampleSnapshot, exampleSnapshotSha256 } from './demo-files.ts';

/** The examples root of the neutral tree: its one plugin directory is `example_synth/`. */
export const AUTHORING_EXAMPLES_DIR: string = fileURLToPath(new URL('../fixtures/authoring/examples/', import.meta.url));

const EXAMPLE_PLUGIN_ID = 'example_synth';

/**
 * Copies the neutral tree to `<destRoot>/<pluginId>` (`example_synth` by default) and returns that directory. With
 * `pluginVersion`, each copied file's top-level `pluginVersion` is replaced and the file re-serialised as
 * `JSON.stringify(doc, null, 2) + '\n'`; else the bytes are copied unchanged. `omit` names files left out; `add` writes
 * further files (a string as UTF-8), after the copies, as given.
 */
export function writeExampleTree(
  destRoot: string,
  options?: {
    readonly pluginId?: string;
    readonly pluginVersion?: string;
    readonly omit?: readonly string[];
    readonly add?: Readonly<Record<string, string | Uint8Array>>;
  },
): string {
  const source = path.join(AUTHORING_EXAMPLES_DIR, EXAMPLE_PLUGIN_ID);
  const dest = path.join(destRoot, options?.pluginId ?? EXAMPLE_PLUGIN_ID);
  fs.mkdirSync(dest, { recursive: true });
  const omit = new Set(options?.omit ?? []);
  for (const name of fs.readdirSync(source)) {
    if (omit.has(name)) continue;
    const bytes = fs.readFileSync(path.join(source, name));
    if (options?.pluginVersion === undefined) {
      fs.writeFileSync(path.join(dest, name), bytes);
      continue;
    }
    const doc = JSON.parse(bytes.toString('utf8')) as Record<string, unknown>;
    doc.pluginVersion = options.pluginVersion;
    fs.writeFileSync(path.join(dest, name), `${JSON.stringify(doc, null, 2)}\n`, 'utf8');
  }
  for (const [name, content] of Object.entries(options?.add ?? {})) {
    fs.writeFileSync(path.join(dest, name), content);
  }
  return dest;
}

/** The example snapshot, its SHA-256 and build, Krate Demo `0.1.0` and the neutral tree's root; `overrides` replace. */
export function examplePackInput(overrides?: Partial<BuildPackInput>): BuildPackInput {
  return {
    snapshot: exampleSnapshot(),
    snapshotSha256: exampleSnapshotSha256(),
    pluginBuild: examplePluginBuild(),
    krateDemoVersion: '0.1.0',
    examplesRoot: AUTHORING_EXAMPLES_DIR,
    ...overrides,
  };
}
