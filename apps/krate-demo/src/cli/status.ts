// `krate-demo status <projectDir>` (plan §3.8; FR-049 to FR-052): reads the project, writes nothing. Phase 14 adds the
// narration (specs/krate-demo-phase14/plan.md section 3.13, PD9; spec FR-037), Phase 15 the settings of the recorded
// assembly (specs/krate-demo-phase15/plan.md section 3.11, PD13; spec FR-062, FR-071).

import * as fs from 'node:fs';
import * as path from 'node:path';

import {
  effectiveSettings, readRenderConfiguration, RENDER_CONFIGURATION_FILE, staleArtifacts,
} from '../assembly/configuration.ts';
import type { StaleArtifact } from '../assembly/index.ts';
import { readAssembly } from '../assembly/schemas.ts';
import { readSnapshot } from '../metadata/snapshot.ts';
import { createNarrationImporter } from '../narration/importer.ts';
import { openProject } from '../project/index.ts';
import type { ProjectManager, StatusLine, StatusReport, StatusState } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { readDemoDocument } from '../project/parts.ts';
import { demoFileErrors } from '../validator/schemas.ts';
import type { DemoFile } from '../validator/types.ts';
import { formatStatus } from './format-status.ts';
import type { NarrationStatus } from './format-status.ts';
import type { CliIo } from './run.ts';

export interface StatusArgs {
  readonly projectDir: string;
}

const DEMO_SCHEMA_VERSION = 1;

/** The demo file, or what is wrong with its bytes: the version first, then the schema. */
function parseDemo(bytes: Uint8Array): DemoFile | string {
  const document = readDemoDocument(bytes);
  if (!document.readable) return 'demo.json is not JSON in UTF-8';
  const { value } = document;
  if (typeof value === 'object' && value !== null && !Array.isArray(value)) {
    const found = 'schemaVersion' in value ? value.schemaVersion : undefined;
    if (found !== DEMO_SCHEMA_VERSION) {
      return `demo.json has schemaVersion ${found === undefined ? 'missing' : JSON.stringify(found)}, ` +
        `this build reads ${String(DEMO_SCHEMA_VERSION)}`;
    }
  }
  const error = demoFileErrors(value)[0];
  if (error === undefined) return value as DemoFile;
  return `demo.json fails its schema at ${error.instancePath === '' ? '/' : error.instancePath}: ${error.message ?? error.keyword}`;
}

/** Never rejects: what stands in the way of the narration is a line of the text, not a failure of `status`. */
async function narrationStatus(pm: ProjectManager, status: StatusReport): Promise<NarrationStatus> {
  const demoPath = path.join(pm.projectDir, expectedPath('demo-file', undefined));
  if (!fs.existsSync(demoPath)) return { segments: [] }; // PD9: nothing to add
  try {
    const demo = parseDemo(fs.readFileSync(demoPath));
    if (typeof demo === 'string') return { notChecked: `${demo}; run krate-demo validate` };
    return { segments: (await createNarrationImporter().readiness({ pm, demo, status })).segments };
  } catch (error) {
    return { notChecked: error instanceof Error ? error.message : String(error) };
  }
}

/** What the settings of now make stale, or why they could not be compared. Never rejects, as `narrationStatus`. */
async function assemblyStatus(
  projectDir: string, status: StatusReport,
): Promise<{ readonly stale: readonly StaleArtifact[]; readonly notChecked?: string }> {
  const recorded = status.lines.find((line) => line.kind === 'assembly-config');
  if (recorded === undefined) return { stale: [] }; // nothing to compare with
  try {
    const read = await readRenderConfiguration(projectDir);
    if (!read.ok) {
      const at = read.pointer === '' ? '' : ` at ${read.pointer}`;
      return { stale: [], notChecked: `${RENDER_CONFIGURATION_FILE}${at}: ${read.message}` };
    }
    const { plugin } = readSnapshot(path.join(projectDir, expectedPath('plugin-metadata', undefined)));
    const assembly = recorded.state === 'missing' ? { kind: 'none' } as const
      : readAssembly(fs.readFileSync(path.join(projectDir, expectedPath('assembly-config', undefined)), 'utf8'));
    return { stale: staleArtifacts(assembly, effectiveSettings(read.configuration, plugin)) };
  } catch (error) {
    return { stale: [], notChecked: error instanceof Error ? error.message : String(error) };
  }
}

/** The report with these artifacts stale too, an earlier reason first. A missing file stays missing. */
function withStale(report: StatusReport, stale: readonly StaleArtifact[]): StatusReport {
  const lines = report.lines.map((line): StatusLine => {
    const found = stale.find((s) => s.kind === line.kind);
    if (found === undefined || line.state === 'missing' || line.state === 'not-recorded') return line;
    return { ...line, state: 'stale', reason: line.reason === undefined ? found.reason : `${line.reason}; ${found.reason}` };
  });
  const counts: Record<StatusState, number> = { current: 0, modified: 0, missing: 0, stale: 0, 'not-recorded': 0 };
  for (const line of lines) counts[line.state] += 1;
  return { lines, counts };
}

export async function statusCommand(args: StatusArgs, io: CliIo): Promise<void> {
  const dir = path.resolve(io.cwd, args.projectDir);
  const pm = await openProject(dir);
  const status = await pm.status();
  const narration = await narrationStatus(pm, status);
  const { stale, notChecked } = await assemblyStatus(pm.projectDir, status);
  io.stdout(formatStatus(dir, withStale(status, stale), narration, notChecked));
}
