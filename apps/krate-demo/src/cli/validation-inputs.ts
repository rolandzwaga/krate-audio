// The inputs `validate` and `run` share (specs/krate-demo-phase7/plan.md section 3.18; spec DS17, FR-060, FR-061): the
// project, the current snapshot and plugin build, and the bytes of demo.json, with DEFAULT_RUN_CONFIGURATION, the
// snapshot's presentation schema and capabilities when it has them (specs/krate-demo-phase12/plan.md section 3.8) and no
// plugin facts. Both refuse before any write when either input is not current.
// run-command.ts imports this module at run time, so it reaches no host module (PD14).

import * as fs from 'node:fs';
import * as path from 'node:path';

import { PackError } from '../authoring/errors.ts';
import { nodeEngineFs, writeFileAtomic } from '../engine/fs.ts';
import { readRunConfiguration } from '../engine/run-configuration.ts';
import { MetadataError } from '../metadata/errors.ts';
import { readSnapshot } from '../metadata/snapshot.ts';
import type { Snapshot } from '../metadata/types.ts';
import { sha256Hex } from '../project/hash.ts';
import { openProject, ProjectError } from '../project/index.ts';
import type { ProjectManager } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { validatePluginBuildShape } from '../project/schema.ts';
import type { ValidationContext } from '../validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../validator/host-profile.ts';
import type { RunConfiguration } from '../validator/host-profile.ts';
import { serializeReport } from '../validator/report.ts';
import type { ValidationReport } from '../validator/report.ts';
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
const REPORT_PATH = expectedPath('validation-report', undefined);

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

/**
 * run-configuration.json's `process` (FR-010), undefined when the file is absent (DS3's fallback); an unreadable or
 * invalid file throws `E_RUN_CONFIGURATION` naming the file and, for an invalid one, the JSON Pointer (FR-009).
 */
export async function runConfigurationOf(projectDir: string): Promise<RunConfiguration | undefined> {
  const read = await readRunConfiguration(projectDir);
  if (read.ok) return read.configuration.process;
  if (read.reason === 'missing') return undefined;
  const at = read.pointer === undefined ? '' : `${read.pointer === '' ? '/' : read.pointer}: `;
  throw new ProjectError('E_RUN_CONFIGURATION', `${read.path}: ${at}${read.message}`, read.path);
}

/**
 * What a demo file is judged with, from a snapshot and its file's SHA-256: the plugin build is the snapshot's own, no
 * run configuration is DEFAULT_RUN_CONFIGURATION. `validate`, `run` and `catalog-diff` build it here
 * (specs/krate-demo-phase22/plan.md PD11).
 */
export function contextOf(
  snapshot: Snapshot,
  snapshotSha256: string,
  runConfiguration: RunConfiguration | undefined,
): ValidationContext {
  const { pluginVersion, bundleSha256 } = snapshot.build;
  return {
    snapshot,
    snapshotSha256,
    pluginBuild: { pluginVersion, bundleSha256 },
    runConfiguration: runConfiguration ?? DEFAULT_RUN_CONFIGURATION,
    ...(snapshot.presentation === undefined ? {} : {
      presentationSchema: snapshot.presentation.schema,
      presentationCapabilities: snapshot.presentation.capabilities,
    }),
  };
}

/**
 * Opens the project and reads what `validate` and `run` judge with; every refusal comes before any write. The run
 * configuration is the project's `run-configuration.json` `process` when the caller read one (Phase 10 FR-010), else
 * DEFAULT_RUN_CONFIGURATION. With `deferCurrency` (`run`, Phase 10 FR-003) an input that is not current is left to the
 * run's precondition check after stage 1 and the lock, as long as its bytes can still be read; when they cannot, stage
 * 1 has nothing to judge with and the currency refusal is thrown here.
 */
export async function loadValidationInputs(
  projectDir: string,
  io: CliIo,
  options?: { readonly runConfiguration?: RunConfiguration; readonly deferCurrency?: boolean },
): Promise<ValidationInputs> {
  const pm = await openProject(path.resolve(io.cwd, projectDir), { env: io.env });
  let notCurrent: ProjectError | null = null;
  try {
    await requireCurrentInputs(pm);
  } catch (error) {
    if (options?.deferCurrency !== true || !(error instanceof ProjectError)) throw error;
    notCurrent = error;
  }
  try {
    return readInputs(pm, options?.runConfiguration);
  } catch (error) {
    throw notCurrent ?? error;
  }
}

function readInputs(pm: ProjectManager, runConfiguration: RunConfiguration | undefined): ValidationInputs {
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
    // plugin-build.json's own values: with `deferCurrency` they can differ from the snapshot's.
    context: { ...contextOf(snapshot, snapshotSha256, runConfiguration), pluginBuild },
  };
}

/**
 * What `recordValidation` did (specs/krate-demo-phase10/tasks.md correction 6): `ok` with the report's SHA-256, or the
 * step that refused. `provenance_bounds` carries the thrown ProjectError; the other three name the input that changed.
 */
export type RecordValidationResult =
  | { readonly ok: true; readonly pm: ProjectManager; readonly reportSha256: string }
  | { readonly ok: false; readonly step: 'provenance_bounds'; readonly error: ProjectError }
  | { readonly ok: false; readonly step: 'demo_changed' | 'snapshot_changed' | 'build_changed'; readonly message: string };

/**
 * Records a report (Phase 7 PD15 steps (4)-(6), extracted from `validate` for `validate` and `run`; Phase 10 PD10):
 * (4) `demo-file` (E_PROVENANCE_BOUNDS is `provenance_bounds`); (5) the recorded demo-file hash equals the validated
 * one; (5b) the manifest's plugin-metadata hash and plugin-build.json's bundleSha256, re-read, equal the validated ones;
 * (6) `validation/validation-report.json` written atomically and recorded as `validation-report`. A report with errors
 * is written and recorded too: Phase 7 FR-062's gate refuses replay records under it. A refusal at (5) or (5b) writes
 * no report; any other error (E_WRITE_FAILED included) is thrown.
 */
export async function recordValidation(
  pm: ProjectManager,
  report: ValidationReport,
  context: ValidationContext,
  env: NodeJS.ProcessEnv,
): Promise<RecordValidationResult> {
  // (4)
  let demoEntry;
  try {
    demoEntry = await pm.record({ kind: 'demo-file', path: DEMO_PATH });
  } catch (error) {
    if (!(error instanceof ProjectError) || error.code !== 'E_PROVENANCE_BOUNDS') throw error;
    return { ok: false, step: 'provenance_bounds', error };
  }

  // (5)
  if (demoEntry.sha256 !== report.demoFile.sha256) {
    return {
      ok: false,
      step: 'demo_changed',
      message: `${DEMO_PATH} changed during validation: validated sha256 ${report.demoFile.sha256}, ` +
        `recorded sha256 ${demoEntry.sha256}`,
    };
  }

  // (5b) The manifest as on disk now: `krate-demo metadata` may have re-recorded both inputs meanwhile.
  const now = await openProject(pm.projectDir, { env });
  const snapshotEntry = now.entries().find((e) => e.kind === 'plugin-metadata' && e.key === undefined);
  if (snapshotEntry?.sha256 !== context.snapshotSha256) {
    return {
      ok: false,
      step: 'snapshot_changed',
      message: `plugin-metadata changed during validation: validated sha256 ${context.snapshotSha256}, ` +
        `recorded sha256 ${snapshotEntry?.sha256 ?? '(none)'}`,
    };
  }
  const bundleSha256 = readPluginBuild(now.projectDir).bundleSha256;
  if (bundleSha256 !== context.pluginBuild.bundleSha256) {
    return {
      ok: false,
      step: 'build_changed',
      message: `plugin-build changed during validation: validated bundleSha256 ${context.pluginBuild.bundleSha256}, ` +
        `plugin-build.json bundleSha256 ${bundleSha256}`,
    };
  }

  // (6)
  const reportFile = inProject(now.projectDir, REPORT_PATH);
  await nodeEngineFs.mkdir(path.dirname(reportFile));
  await writeFileAtomic(nodeEngineFs, reportFile, serializeReport(report));
  const reportEntry = await now.record({ kind: 'validation-report', path: REPORT_PATH });
  return { ok: true, pm: now, reportSha256: reportEntry.sha256 };
}

/**
 * The stderr line of a failed command: `krate-demo <command>: <code or name_>: <message>` (metadata.ts's form); a
 * PackError names its code as a ProjectError does (Phase 8 PD3).
 */
export function failureLine(
  command: 'validate' | 'run' | 'export-pack' | 'narration-script' | 'import-voice' | 'presentation' | 'preview' | 'export',
  error: unknown,
): string {
  const name =
    error instanceof ProjectError || error instanceof PackError
      ? error.code
      : error instanceof MetadataError
        ? error.name_
        : undefined;
  const message = (error instanceof Error ? error.message : String(error)).trimEnd();
  return `krate-demo ${command}: ${name === undefined ? '' : `${name}: `}${message}\n`;
}
