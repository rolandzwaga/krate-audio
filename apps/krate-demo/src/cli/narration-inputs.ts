// The inputs `narration-script`, `import-voice` and `status` share (specs/krate-demo-phase14/plan.md section 3.13; spec
// FR-002, FR-007): the project under a current, valid validation report, and the one check for a folder that must lie
// outside it.

import * as fs from 'node:fs';
import * as path from 'node:path';

import type { NarrationProject } from '../narration/index.ts';
import { sha256Hex } from '../project/hash.ts';
import { openProject, ProjectError } from '../project/index.ts';
import type { StatusReport } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { isInside } from '../project/paths.ts';
import type { ValidationReport } from '../validator/report.ts';
import { validateReportShape } from '../validator/schemas.ts';
import type { DemoFile } from '../validator/types.ts';

export interface NarrationInputs extends NarrationProject {
  readonly projectDir: string;
  /** The SHA-256 of the bytes `demo` was parsed from. */
  readonly demoSha256: string;
  readonly status: StatusReport;
}

/** The inputs that must be recorded and current, each with the command that makes it so. */
const REQUIRED = [
  { kind: 'demo-file', fix: 'run krate-demo validate first' },
  { kind: 'plugin-metadata', fix: 'run krate-demo metadata, then krate-demo validate' },
  { kind: 'validation-report', fix: 'run krate-demo validate first' },
] as const;

const REPORT_SCHEMA_VERSION = 1;

function reasonOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function requireCurrent(status: StatusReport): void {
  for (const { kind, fix } of REQUIRED) {
    const line = status.lines.find((l) => l.kind === kind && l.key === undefined);
    if (line === undefined) throw new ProjectError('E_INPUT_NOT_RECORDED', `${kind} is not recorded; ${fix}`, kind);
    if (line.state !== 'current') {
      const why = line.reason === undefined ? '' : ` (${line.reason})`;
      throw new ProjectError('E_INPUT_NOT_CURRENT', `${kind} is ${line.state}${why}; ${fix}`, kind);
    }
  }
}

/** The file of `kind`, which the status found current a moment ago: one that cannot be read has changed since. */
function readInput(projectDir: string, kind: 'demo-file' | 'validation-report'): Uint8Array {
  try {
    return fs.readFileSync(path.join(projectDir, ...expectedPath(kind, undefined).split('/')));
  } catch (error) {
    throw new ProjectError('E_INPUT_NOT_CURRENT',
      `${kind} cannot be read (${reasonOf(error)}); run krate-demo validate first`, kind);
  }
}

function parseJson(bytes: Uint8Array): unknown {
  return JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
}

/** The report, its version checked before its schema, and valid. */
function readValidReport(projectDir: string): ValidationReport {
  const refuse = (detail: string): ProjectError =>
    new ProjectError('E_REPORT_INVALID', `validation-report ${detail}; run krate-demo validate first`, 'validation-report');
  const bytes = readInput(projectDir, 'validation-report');
  let value: unknown;
  try {
    value = parseJson(bytes);
  } catch (error) {
    throw refuse(`is not JSON: ${reasonOf(error)}`);
  }
  if (typeof value === 'object' && value !== null && 'schemaVersion' in value
    && value.schemaVersion !== REPORT_SCHEMA_VERSION) {
    throw refuse(`schemaVersion: found ${JSON.stringify(value.schemaVersion)}, ` +
      `this build reads ${String(REPORT_SCHEMA_VERSION)}`);
  }
  const issue = validateReportShape(value)[0];
  if (issue !== undefined) {
    const at = issue.instancePath === '' ? '/' : issue.instancePath;
    throw refuse(`fails its schema at ${at}: ${issue.keyword} (${issue.message})`);
  }
  const report = value as ValidationReport;
  if (!report.valid) throw refuse('has errors: demo.json is not valid');
  return report;
}

/** Refuses with a `ProjectError` naming `krate-demo validate` unless the report is current and valid. */
export async function loadNarrationProject(projectDir: string, env: NodeJS.ProcessEnv): Promise<NarrationInputs> {
  const pm = await openProject(projectDir, { env });
  const status = await pm.status();
  requireCurrent(status);
  const report = readValidReport(pm.projectDir);

  // Read once: the status hashed the file earlier, so the bytes parsed here are bound to the report by their own hash.
  const demoBytes = readInput(pm.projectDir, 'demo-file');
  const demoSha256 = sha256Hex(demoBytes);
  if (demoSha256 !== report.demoFile.sha256) {
    throw new ProjectError('E_INPUT_NOT_CURRENT',
      `demo-file changed after it was validated: validated sha256 ${report.demoFile.sha256}, ` +
        `found sha256 ${demoSha256}; run krate-demo validate first`, 'demo-file');
  }
  return { pm, projectDir: pm.projectDir, demo: parseJson(demoBytes) as DemoFile, demoSha256, status };
}

/** The real path of `folder`, or of its nearest parent that exists; null when none does (an absent drive). */
function nearestRealPath(folder: string): string | null {
  for (let at = path.resolve(folder); ; at = path.dirname(at)) {
    try {
      return fs.realpathSync.native(at);
    } catch (error) {
      if (!(error instanceof Error && 'code' in error && (error.code === 'ENOENT' || error.code === 'ENOTDIR'))) throw error;
      if (path.dirname(at) === at) return null;
    }
  }
}

/** By real path: a junction, a short name or another letter case does not hide a folder inside the project. */
export function isFolderInProject(projectDir: string, folder: string): boolean {
  const real = nearestRealPath(folder);
  return real !== null && isInside(fs.realpathSync.native(projectDir), real);
}
