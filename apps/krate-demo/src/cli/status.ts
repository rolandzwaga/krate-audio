// `krate-demo status <projectDir>` (plan §3.8; FR-049 to FR-052): reads the project, writes nothing. Phase 14 adds the
// narration (specs/krate-demo-phase14/plan.md section 3.13, PD9; spec FR-037).

import * as fs from 'node:fs';
import * as path from 'node:path';

import { createNarrationImporter } from '../narration/importer.ts';
import { openProject } from '../project/index.ts';
import type { ProjectManager, StatusReport } from '../project/index.ts';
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

export async function statusCommand(args: StatusArgs, io: CliIo): Promise<void> {
  const dir = path.resolve(io.cwd, args.projectDir);
  const pm = await openProject(dir);
  const status = await pm.status();
  io.stdout(formatStatus(dir, status, await narrationStatus(pm, status)));
}
