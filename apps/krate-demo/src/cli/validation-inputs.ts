// The inputs `validate` and `run` share (specs/krate-demo-phase7/plan.md section 3.18; spec DS17, FR-060, FR-061): the
// project, the current snapshot and plugin build, and the bytes of demo.json, with DEFAULT_RUN_CONFIGURATION, no
// presentation schema and no plugin facts. Both refuse before any write when either input is not current.
// run-gate.ts imports this module at run time, so it reaches no host module (PD14).

import * as fs from 'node:fs';
import * as path from 'node:path';

import { PackError } from '../authoring/errors.ts';
import { MetadataError } from '../metadata/errors.ts';
import { readSnapshot } from '../metadata/snapshot.ts';
import { sha256Hex } from '../project/hash.ts';
import { openProject, ProjectError } from '../project/index.ts';
import type { ProjectManager } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { validatePluginBuildShape } from '../project/schema.ts';
import type { ValidationContext } from '../validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../validator/host-profile.ts';
import type { CliIo } from './run.ts';

export interface ValidationInputs {
  readonly pm: ProjectManager;
  readonly demoBytes: Uint8Array;
  readonly context: ValidationContext;
}

/** What plugin-build.json says about the build: the two members the validator binds (DS17). */
export interface PluginBuildFacts {
  readonly pluginVersion: string;
  readonly bundleSha256: string;
}

const DEMO_PATH = expectedPath('demo-file', undefined);
const SNAPSHOT_PATH = expectedPath('plugin-metadata', undefined);
const BUILD_PATH = expectedPath('plugin-build', undefined);

function inProject(projectDir: string, relative: string): string {
  return path.join(projectDir, ...relative.split('/'));
}

/** Refuses unless plugin-build and plugin-metadata are both recorded and current (DS17). */
export async function requireCurrentInputs(pm: ProjectManager): Promise<void> {
  const { lines } = await pm.status();
  for (const kind of ['plugin-build', 'plugin-metadata'] as const) {
    const line = lines.find((l) => l.kind === kind && l.key === undefined);
    if (line === undefined) {
      throw new ProjectError('E_INPUT_NOT_RECORDED', `${kind} is not recorded; run krate-demo metadata first`, kind);
    }
    if (line.state !== 'current') {
      const why = line.reason === undefined ? '' : ` (${line.reason})`;
      throw new ProjectError('E_INPUT_NOT_CURRENT', `${kind} is ${line.state}${why}; run krate-demo metadata first`, kind);
    }
  }
}

/** metadata/plugin-build.json's pluginVersion and bundleSha256, checked against its schema. */
export function readPluginBuild(projectDir: string): PluginBuildFacts {
  const file = inProject(projectDir, BUILD_PATH);
  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(fs.readFileSync(file)));
  } catch (error) {
    const reason = error instanceof Error ? error.message : String(error);
    throw new ProjectError('E_PLUGIN_BUILD_INVALID', `plugin-build ${file} is not JSON: ${reason}`, 'plugin-build');
  }
  const issue = validatePluginBuildShape(value)[0];
  if (issue !== undefined) {
    const at = issue.instancePath === '' ? '/' : issue.instancePath;
    throw new ProjectError(
      'E_PLUGIN_BUILD_INVALID',
      `plugin-build fails its schema at ${at}: ${issue.keyword} (${issue.message})`,
      'plugin-build',
    );
  }
  const build = value as PluginBuildFacts;
  return { pluginVersion: build.pluginVersion, bundleSha256: build.bundleSha256 };
}

/** Opens the project and reads what `validate` and `run` judge with; every refusal comes before any write. */
export async function loadValidationInputs(projectDir: string, io: CliIo): Promise<ValidationInputs> {
  const pm = await openProject(path.resolve(io.cwd, projectDir), { env: io.env });
  await requireCurrentInputs(pm);

  // The hash is of the bytes the snapshot was parsed from: they are read again after parsing and must not have changed.
  const snapshotFile = inProject(pm.projectDir, SNAPSHOT_PATH);
  const snapshotSha256 = sha256Hex(fs.readFileSync(snapshotFile));
  const snapshot = readSnapshot(snapshotFile);
  if (sha256Hex(fs.readFileSync(snapshotFile)) !== snapshotSha256) {
    throw new ProjectError(
      'E_INPUT_NOT_CURRENT',
      'plugin-metadata changed while it was read; run krate-demo metadata first',
      'plugin-metadata',
    );
  }
  const pluginBuild = readPluginBuild(pm.projectDir);

  const demoFile = inProject(pm.projectDir, DEMO_PATH);
  let demoBytes: Uint8Array;
  try {
    demoBytes = new Uint8Array(fs.readFileSync(demoFile));
  } catch (error) {
    if (error instanceof Error && 'code' in error && error.code === 'ENOENT') {
      throw new ProjectError('E_FILE_MISSING', `${DEMO_PATH} is missing: ${demoFile}`, 'demo-file');
    }
    throw error;
  }

  return {
    pm,
    demoBytes,
    context: { snapshot, snapshotSha256, pluginBuild, runConfiguration: DEFAULT_RUN_CONFIGURATION },
  };
}

/**
 * The stderr line of a failed command: `krate-demo <command>: <code or name_>: <message>` (metadata.ts's form); a
 * PackError names its code as a ProjectError does (Phase 8 PD3).
 */
export function failureLine(command: 'validate' | 'run' | 'export-pack', error: unknown): string {
  const name =
    error instanceof ProjectError || error instanceof PackError
      ? error.code
      : error instanceof MetadataError
        ? error.name_
        : undefined;
  const message = (error instanceof Error ? error.message : String(error)).trimEnd();
  return `krate-demo ${command}: ${name === undefined ? '' : `${name}: `}${message}\n`;
}
