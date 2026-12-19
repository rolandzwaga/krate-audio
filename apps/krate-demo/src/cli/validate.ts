// `krate-demo validate <projectDir>` (specs/krate-demo-phase7/plan.md section 3.18, PD15; spec FR-060): validate
// demo.json, write and record validation/validation-report.json, print the rendering; exit 0 when valid, else 1.
// PD15's order: (1) the arguments; (2) the inputs, refusing before any write; (3) validation in memory; (4)-(6)
// `recordValidation` (src/cli/validation-inputs.ts; an E_PROVENANCE_BOUNDS refusal prints the rendering and the refusal
// and writes nothing more); (7) the rendering.
// Phase 10 (specs/krate-demo-phase10/plan.md section 3.2, PD10, PD11; spec FR-009, FR-010, FR-053): step (2) first
// reads run-configuration.json (missing: DEFAULT_RUN_CONFIGURATION; unreadable or invalid: E_RUN_CONFIGURATION, exit 1)
// and validates under its `process`, then refuses on a live or unreadable run lock with exit 6, before any write.

import * as path from 'node:path';

import { lockHeldLine, readLockState } from '../engine/jobs.ts';
import { readRunConfiguration } from '../engine/run-configuration.ts';
import { ProjectError } from '../project/index.ts';
import { validateDemo } from '../validator/gate.ts';
import type { RunConfiguration } from '../validator/host-profile.ts';
import { renderReportText } from '../validator/render-text.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';
import { failureLine, loadValidationInputs, recordValidation } from './validation-inputs.ts';

/**
 * run-configuration.json's `process` (FR-010), undefined when the file is absent (DS3's fallback); an unreadable or
 * invalid file throws `E_RUN_CONFIGURATION` naming the file and, for an invalid one, the JSON Pointer (FR-009).
 */
async function runConfigurationOf(projectDir: string): Promise<RunConfiguration | undefined> {
  const read = await readRunConfiguration(projectDir);
  if (read.ok) return read.configuration.process;
  if (read.reason === 'missing') return undefined;
  const at = read.pointer === undefined ? '' : `${read.pointer === '' ? '/' : read.pointer}: `;
  throw new ProjectError('E_RUN_CONFIGURATION', `${read.path}: ${at}${read.message}`, read.path);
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
    // (2) The run configuration, the lock (PD11: only `run` recovers a stale one), then the inputs.
    const projectDir = path.resolve(io.cwd, parsed.projectDir);
    const runConfiguration = await runConfigurationOf(projectDir);
    const lock = await readLockState(projectDir);
    if (lock.kind === 'live' || lock.kind === 'unreadable') {
      io.stderr(`${lockHeldLine('validate', lock)}\n`);
      return 6;
    }
    const { pm, demoBytes, context } = await loadValidationInputs(
      parsed.projectDir,
      io,
      runConfiguration === undefined ? undefined : { runConfiguration },
    );

    // (3)
    const { report } = validateDemo(demoBytes, context);
    const rendering = renderReportText(report);

    // (4) to (6)
    const recorded = await recordValidation(pm, report, context, io.env);
    if (!recorded.ok) {
      if (recorded.step === 'provenance_bounds') {
        io.stdout(rendering);
        io.stderr(failureLine('validate', recorded.error));
      } else {
        io.stderr(`krate-demo validate: ${recorded.message}\n`);
      }
      return 1;
    }

    // (7)
    io.stdout(rendering);
    return report.valid ? 0 : 1;
  } catch (error) {
    io.stderr(failureLine('validate', error));
    return 1;
  }
}
