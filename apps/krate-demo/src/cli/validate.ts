// `krate-demo validate <projectDir>` (specs/krate-demo-phase7/plan.md section 3.18, PD15; spec FR-060): validate
// demo.json, write and record validation/validation-report.json, print the rendering; exit 0 when valid, else 1.
// PD15's order: (1) the arguments; (2) the inputs, refusing before any write; (3) validation in memory; (4) record
// demo-file (an E_PROVENANCE_BOUNDS refusal prints the rendering and the refusal and writes nothing more); (5) the
// recorded demo-file hash equals the validated one; (5b) the manifest's plugin-metadata hash and plugin-build.json's
// bundleSha256, re-read, equal the validated ones; (6) the report written atomically and recorded; (7) the rendering.

import { randomBytes } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

import { nodeFsOps } from '../project/fs-ops.ts';
import { openProject, ProjectError } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import { validateDemo } from '../validator/gate.ts';
import { renderReportText } from '../validator/render-text.ts';
import { serializeReport } from '../validator/report.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';
import { failureLine, loadValidationInputs, readPluginBuild } from './validation-inputs.ts';

const DEMO_PATH = expectedPath('demo-file', undefined);
const REPORT_PATH = expectedPath('validation-report', undefined);

// The rename idiom of src/cli/metadata.ts:39-56 (Phase 4 PD12): an indexer or antivirus holding the file open is
// retried; any other error fails at once.
const RENAME_ATTEMPTS = 5;
const RENAME_RETRY_MS = 50;
const TRANSIENT_RENAME_CODES: readonly unknown[] = ['EPERM', 'EACCES', 'EBUSY'];

async function renameWithRetry(from: string, to: string): Promise<void> {
  for (let attempt = 1; ; attempt += 1) {
    try {
      await nodeFsOps.rename(from, to);
      return;
    } catch (error) {
      const code = error instanceof Error && 'code' in error ? error.code : undefined;
      if (attempt >= RENAME_ATTEMPTS || !TRANSIENT_RENAME_CODES.includes(code)) throw error;
      await delay(RENAME_RETRY_MS);
    }
  }
}

/** Writes `<target>.<pid>.<8 hex>.tmp`, then renames it over `target` (src/cli/metadata.ts:62-80). */
async function writeFileAtomic(target: string, text: string): Promise<void> {
  const tmp = `${target}.${String(process.pid)}.${randomBytes(4).toString('hex')}.tmp`;
  try {
    await nodeFsOps.writeFile(tmp, text);
    await renameWithRetry(tmp, target);
  } catch (error) {
    await nodeFsOps.rm(tmp);
    const cause = error instanceof Error ? error.message : String(error);
    throw new ProjectError('E_WRITE_FAILED', `${path.basename(target)} could not be written: ${cause}`, target);
  }
}

export async function validateCommand(args: readonly string[], io: CliIo): Promise<ExitCode> {
  // (1)
  let parsed;
  try {
    parsed = parseCommand('validate', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo validate: ${error.message}\n${error.usage}\n`);
    return 2;
  }

  try {
    // (2) and (3)
    const { pm, demoBytes, context } = await loadValidationInputs(parsed.projectDir, io);
    const { report } = validateDemo(demoBytes, context);
    const rendering = renderReportText(report);

    // (4)
    let demoEntry;
    try {
      demoEntry = await pm.record({ kind: 'demo-file', path: DEMO_PATH });
    } catch (error) {
      if (!(error instanceof ProjectError) || error.code !== 'E_PROVENANCE_BOUNDS') throw error;
      io.stdout(rendering);
      io.stderr(failureLine('validate', error));
      return 1;
    }

    // (5)
    if (demoEntry.sha256 !== report.demoFile.sha256) {
      io.stderr(
        `krate-demo validate: ${DEMO_PATH} changed during validation: validated sha256 ${report.demoFile.sha256}, ` +
          `recorded sha256 ${demoEntry.sha256}\n`,
      );
      return 1;
    }

    // (5b) The manifest as on disk now: `krate-demo metadata` may have re-recorded both inputs meanwhile.
    const now = await openProject(pm.projectDir, { env: io.env });
    const snapshotEntry = now.entries().find((e) => e.kind === 'plugin-metadata' && e.key === undefined);
    if (snapshotEntry?.sha256 !== context.snapshotSha256) {
      io.stderr(
        `krate-demo validate: plugin-metadata changed during validation: validated sha256 ${context.snapshotSha256}, ` +
          `recorded sha256 ${snapshotEntry?.sha256 ?? '(none)'}\n`,
      );
      return 1;
    }
    const bundleSha256 = readPluginBuild(now.projectDir).bundleSha256;
    if (bundleSha256 !== context.pluginBuild.bundleSha256) {
      io.stderr(
        `krate-demo validate: plugin-build changed during validation: validated bundleSha256 ` +
          `${context.pluginBuild.bundleSha256}, plugin-build.json bundleSha256 ${bundleSha256}\n`,
      );
      return 1;
    }

    // (6) A report with errors is written and recorded too: FR-062's gate refuses replay records under it.
    const reportFile = path.join(now.projectDir, ...REPORT_PATH.split('/'));
    fs.mkdirSync(path.dirname(reportFile), { recursive: true });
    await writeFileAtomic(reportFile, serializeReport(report));
    await now.record({ kind: 'validation-report', path: REPORT_PATH });

    // (7)
    io.stdout(rendering);
    return report.valid ? 0 : 1;
  } catch (error) {
    io.stderr(failureLine('validate', error));
    return 1;
  }
}
