// The command dispatcher: runCli maps a command line to an exit code (plan §3.8; FR-057 to FR-064).

import { ProjectError } from '../project/errors.ts';
import { catalogDiffCommand } from './catalog-diff.ts';
import { exportPackCommand } from './export-pack.ts';
import { exportCommand } from './export.ts';
import { HELP_TEXT, packageVersion } from './help.ts';
import { importVoiceCommand } from './import-voice.ts';
import { initCommand } from './init.ts';
import { metadataCommand } from './metadata.ts';
import { narrationScriptCommand } from './narration-script.ts';
import { previewCommand } from './preview.ts';
import { runRunCommand } from './run-command.ts';
import type { LineSource, SignalSeam } from './run-command.ts';
import { statusCommand } from './status.ts';
import { parseCommand, TOP_USAGE, UsageError } from './usage.ts';
import { validateCommand } from './validate.ts';
import type { CommandName } from './usage.ts';

export type ExitCode = 0 | 1 | 2 | 4 | 5 | 6;

export interface CliIo {
  readonly cwd: string;
  readonly env: NodeJS.ProcessEnv;
  readonly stdout: (text: string) => void;
  readonly stderr: (text: string) => void;
  /** run's stdin line commands (Phase 10 PD13); only main.ts binds stdin. */
  readonly stdinLines?: () => LineSource;
  /** run's SIGINT / SIGBREAK seam (PD13); unset means process signals. */
  readonly signals?: SignalSeam;
}

/** The commands with a module of their own that parses, prints and exits. */
type OwnCommand = 'metadata' | 'validate' | 'run' | 'export-pack' | 'narration-script' | 'import-voice' | 'presentation'
  | 'preview' | 'export' | 'catalog-diff';

async function runCommand(sub: Exclude<CommandName, OwnCommand>, args: readonly string[], io: CliIo): Promise<ExitCode> {
  let parsed;
  try {
    parsed = parseCommand(sub, args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo ${sub}: ${error.message}\n${error.usage}\n`);
    return 2;
  }
  try {
    if (parsed.sub === 'init') await initCommand({ projectDir: parsed.projectDir, module: parsed.module }, io);
    else await statusCommand({ projectDir: parsed.projectDir }, io);
    return 0;
  } catch (error) {
    if (error instanceof ProjectError) {
      io.stderr(`krate-demo ${sub}: ${error.message}\n`);
      return 1;
    }
    // Anything else is a defect.
    io.stderr(`${error instanceof Error ? error.message : String(error)}\n`);
    return 1;
  }
}

export async function runCli(argv: readonly string[], io: CliIo): Promise<ExitCode> {
  const [first, ...rest] = argv;
  if (first === undefined || (first === '--help' && rest.length === 0)) {
    io.stdout(HELP_TEXT);
    return 0;
  }
  if (first === '--version' && rest.length === 0) {
    io.stdout(`${packageVersion()}\n`);
    return 0;
  }
  if (first === 'init' || first === 'status') return runCommand(first, rest, io);
  if (first === 'metadata') return metadataCommand(rest, io);
  if (first === 'export-pack') return exportPackCommand(rest, io);
  if (first === 'narration-script') return narrationScriptCommand(rest, io);
  if (first === 'import-voice') return importVoiceCommand(rest, io);
  if (first === 'preview') return previewCommand(rest, io);
  if (first === 'export') return exportCommand(rest, io);
  if (first === 'catalog-diff') return catalogDiffCommand(rest, io);
  if (first === 'validate') return validateCommand(rest, io);
  if (first === 'run') return runRunCommand(rest, io);
  if (first === 'presentation') {
    // Loaded only here: it reaches the host, which no other command but metadata and run needs.
    const { presentationCommand } = await import('./presentation.ts');
    return presentationCommand(rest, io);
  }

  let problem: string;
  if (first === '--help' || first === '--version') problem = `unexpected argument '${rest[0] ?? ''}'`;
  else if (first.startsWith('-')) problem = `unknown option '${first}'`;
  else problem = `unknown subcommand '${first}'`;
  io.stderr(`krate-demo: ${problem}\n${TOP_USAGE}\n`);
  return 2;
}
