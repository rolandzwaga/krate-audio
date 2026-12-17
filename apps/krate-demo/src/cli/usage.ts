// Argument parsing for the two working subcommands and the usage errors (plan §3.8; FR-062, FR-013).
// util.parseArgs with strict: true (https://nodejs.org/docs/latest-v24.x/api/util.html, util.parseArgs([config])):
// an unknown option throws ERR_PARSE_ARGS_UNKNOWN_OPTION, an option without its value
// ERR_PARSE_ARGS_INVALID_OPTION_VALUE (both measured on Node v24.23.0).

import { parseArgs } from 'node:util';

export const TOP_USAGE = 'Usage: krate-demo <subcommand> [options]';
export const INIT_USAGE = 'Usage: krate-demo init <projectDir> --module <bundle.vst3>';
export const STATUS_USAGE = 'Usage: krate-demo status <projectDir>';

/** A command line the subcommand cannot run: `message` names the problem, `usage` is the subcommand's usage line. */
export class UsageError extends Error {
  override name = 'UsageError';
  readonly usage: string;

  constructor(message: string, usage: string) {
    super(message);
    this.usage = usage;
  }
}

export type CommandName = 'init' | 'status';

export type ParsedCommand =
  | { readonly sub: 'init'; readonly projectDir: string; readonly module: string }
  | { readonly sub: 'status'; readonly projectDir: string };

function errorCode(error: unknown): unknown {
  return error instanceof Error && 'code' in error ? error.code : undefined;
}

/** The problem a parseArgs error names, in this CLI's words. */
function parseProblem(error: unknown): string {
  const message = error instanceof Error ? error.message : String(error);
  const quoted = /'([^']+)'/.exec(message)?.[1];
  const code = errorCode(error);
  if (code === 'ERR_PARSE_ARGS_UNKNOWN_OPTION' && quoted !== undefined) return `unknown option '${quoted}'`;
  if (code === 'ERR_PARSE_ARGS_INVALID_OPTION_VALUE' && quoted !== undefined) {
    return `option '${quoted.split(' ')[0] ?? quoted}' needs a value`;
  }
  return message.split('\n')[0] ?? message;
}

/** Parses the arguments after `sub`; throws UsageError for anything FR-062 calls a usage error. */
export function parseCommand(sub: CommandName, args: readonly string[]): ParsedCommand {
  const usage = sub === 'init' ? INIT_USAGE : STATUS_USAGE;
  const strictParse = <T>(parse: () => T): T => {
    try {
      return parse();
    } catch (error) {
      throw new UsageError(parseProblem(error), usage);
    }
  };
  const onePositional = (positionals: readonly string[]): string => {
    const [projectDir, extra] = positionals;
    if (projectDir === undefined) throw new UsageError('missing <projectDir>', usage);
    if (extra !== undefined) throw new UsageError(`unexpected argument '${extra}'`, usage);
    return projectDir;
  };

  if (sub === 'status') {
    const { positionals } = strictParse(() =>
      parseArgs({ args: [...args], options: {}, strict: true, allowPositionals: true }),
    );
    return { sub, projectDir: onePositional(positionals) };
  }
  const { values, positionals } = strictParse(() =>
    parseArgs({ args: [...args], options: { module: { type: 'string' } }, strict: true, allowPositionals: true }),
  );
  const projectDir = onePositional(positionals);
  if (values.module === undefined) throw new UsageError('missing required option --module <bundle.vst3>', usage);
  return { sub, projectDir, module: values.module };
}
