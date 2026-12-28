// How the validation reports of this folder are made (specs/krate-demo-phase23/tasks.md T011; plan section 7.1; spec SC-001,
// FR-022). Used by tests/unit/demo-versions.test.ts and, once, by the script that wrote the reports with the code of the phase
// base (specs/krate-demo-phase23/evidence/write-base-reports.mjs), so nothing here may use Vitest's functions: plain Node
// runs it.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { readSnapshot } from '../../../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../../../src/project/hash.ts';
import { validateDemo } from '../../../../src/validator/gate.ts';
import type { ValidationContext } from '../../../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../../../src/validator/host-profile.ts';
import type { RunConfiguration } from '../../../../src/validator/host-profile.ts';
import { renderReportText } from '../../../../src/validator/render-text.ts';
import { serializeReport } from '../../../../src/validator/report.ts';
import type { ValidationReport } from '../../../../src/validator/report.ts';

const REPO_ROOT = fileURLToPath(new URL('../../../../../../', import.meta.url));
const DEMO_FILES = 'apps/krate-demo/tests/fixtures/demo-files';

export const EXAMPLES = 'apps/krate-demo/authoring/examples';
/** The demo files of the accepted trials. */
export const TRIAL_FILES: readonly string[] = [
  '2026-12-18-profundum-phase8-1',
  '2026-12-25-profundum-phase16-1',
  '2026-12-27-seraphis-phase16-1',
].map((trial) => `specs/krate-demo/trials/${trial}/rounds/1/demo.json`);

/** index.json. */
export interface BaseIndex {
  readonly schemaVersion: 1;
  readonly phaseBase: string;
  /** From the repository root with "/": the examples that `git ls-tree` lists at the phase base, and the trial files. */
  readonly files: readonly string[];
}

/** The two forms of a report. */
export interface ReportPair { readonly json: string; readonly text: string }

/** The extension of a report's text. Not `.txt`: report-text.test.ts takes every such file below demo-files/ for a pin. */
export const TEXT_EXTENSION = '.text';

const abs = (file: string): string => path.join(REPO_ROOT, file);

/** The pair of a demo file: its path in this folder, without `.json` and `.text`. */
export function pairName(file: string): string {
  if (file.startsWith(`${EXAMPLES}/`)) return file.slice(path.posix.dirname(EXAMPLES).length + 1, -'.json'.length);
  if (TRIAL_FILES.includes(file)) return `trials/${file.split('/')[3] ?? ''}`;
  throw new Error(`${file}: neither an example nor the file of an accepted trial`);
}

interface Used { readonly snapshot: string; readonly runConfiguration: RunConfiguration }

/** The snapshot and run configuration that the file's present test (examples) or its own record (trials) uses. */
function usedWith(file: string): Used {
  if (file.startsWith(`${EXAMPLES}/profundum/`)) { // authoring-examples-profundum.test.ts
    return { snapshot: `${DEMO_FILES}/profundum/plugin-metadata-presentation.json`, runConfiguration: DEFAULT_RUN_CONFIGURATION };
  }
  if (file.startsWith(`${EXAMPLES}/seraphis/`)) { // authoring-examples-seraphis.test.ts
    return { snapshot: `${DEMO_FILES}/seraphis/plugin-metadata.json`, runConfiguration: DEFAULT_RUN_CONFIGURATION };
  }
  if (!TRIAL_FILES.includes(file)) throw new Error(`${file}: no known snapshot`);
  const trial = path.posix.join(file, '../../..');
  const own = abs(`${trial}/run-configuration.json`); // the trial of Phase 8 has none
  return {
    snapshot: `${trial}/plugin-metadata.json`,
    runConfiguration: fs.existsSync(own)
      ? (JSON.parse(fs.readFileSync(own, 'utf8')) as { readonly process: RunConfiguration }).process : DEFAULT_RUN_CONFIGURATION,
  };
}

/** The context, as `krate-demo validate` builds it when the plugin build is the snapshot's own. */
function contextOf(used: Used): ValidationContext {
  const snapshot = readSnapshot(abs(used.snapshot));
  const { pluginVersion, bundleSha256 } = snapshot.build;
  return {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(abs(used.snapshot))),
    pluginBuild: { pluginVersion, bundleSha256 },
    runConfiguration: used.runConfiguration,
    ...(snapshot.presentation === undefined ? {} : {
      presentationSchema: snapshot.presentation.schema,
      presentationCapabilities: snapshot.presentation.capabilities,
    }),
  };
}

/**
 * The snapshots of the examples are made again when their plugin's presentation schema changes (T091). So the members that
 * name one snapshot are one word each; nothing else is. A trial keeps its own snapshot, and its report has no such word.
 */
function withWords(report: ValidationReport): ValidationReport {
  return {
    ...report,
    snapshot: { ...report.snapshot, sha256: 'hash-of-the-snapshot' },
    pluginBuild: { ...report.pluginBuild, bundleSha256: 'hash-of-the-bundle' },
    ...(report.presentationSchema === undefined ? {} : {
      presentationSchema: { ...report.presentationSchema, schemaRevision: 'schema-revision' as unknown as number },
    }),
  };
}

/** Today's report of a demo file. `bytes` stand in for the file's own. */
export function reportPair(file: string, bytes: Uint8Array = new Uint8Array(fs.readFileSync(abs(file)))): ReportPair {
  const { report } = validateDemo(bytes, contextOf(usedWith(file)));
  const kept = TRIAL_FILES.includes(file) ? report : withWords(report);
  return { json: serializeReport(kept), text: renderReportText(kept) };
}
