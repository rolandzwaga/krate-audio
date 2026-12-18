// `krate-demo run <projectDir>` up to the gate (specs/krate-demo-phase7/plan.md section 3.18, PD14, PD18; spec
// FR-061): the same inputs as `validate`, validateDemo in memory, no write; invalid: the rendering on stdout, exit 1;
// valid: PD18's line on stderr, exit 3 (replay is roadmap Phase 10). Its runtime imports are the four below and nothing
// else; CliIo and ExitCode come from run.ts as types only (PD14), so no host module is reachable.

import { validateDemo } from '../validator/gate.ts';
import { renderReportText } from '../validator/render-text.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';
import { failureLine, loadValidationInputs } from './validation-inputs.ts';

const RUN_NOT_IMPLEMENTED_LINE = 'krate-demo run: replay not implemented yet (roadmap Phase 10)\n';

export async function runGateCommand(args: readonly string[], io: CliIo): Promise<ExitCode> {
  let parsed;
  try {
    parsed = parseCommand('run', args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo run: ${error.message}\n${error.usage}\n`);
    return 2;
  }

  try {
    const { demoBytes, context } = await loadValidationInputs(parsed.projectDir, io);
    const { report } = validateDemo(demoBytes, context);
    if (!report.valid) {
      io.stdout(renderReportText(report));
      return 1;
    }
    io.stderr(RUN_NOT_IMPLEMENTED_LINE);
    return 3;
  } catch (error) {
    io.stderr(failureLine('run', error));
    return 1;
  }
}
