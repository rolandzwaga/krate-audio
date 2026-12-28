// FR-001's parse half: the `export-pack` command line through `parseCommand` (specs/krate-demo-phase8/plan.md section
// 3.9; tasks.md T002 and correction 2). The command itself is export-pack-cli.test.ts's (T040).

import { describe, expect, it } from 'vitest';

import { EXPORT_PACK_USAGE, parseCommand, UsageError } from '../../src/cli/usage.ts';

// The test's own copy of the usage line (plan section 3.9; krate-demo-phase22 FR-030).
const USAGE = 'Usage: krate-demo export-pack <projectDir> --out <parentDir> [--changes-from <old snapshot>]';

describe('FR-001 export-pack usage', () => {
  it('parses <projectDir> --out <parentDir>', () => {
    expect(parseCommand('export-pack', ['p', '--out', 'o'])).toEqual({ sub: 'export-pack', projectDir: 'p', out: 'o' });
    expect(parseCommand('export-pack', ['p', '--out=o'])).toEqual({ sub: 'export-pack', projectDir: 'p', out: 'o' });
  });

  it('--changes-from is a member only when it is given (krate-demo-phase22 FR-030)', () => {
    expect(parseCommand('export-pack', ['p', '--out', 'd', '--changes-from', 'f'])).toStrictEqual(
      { sub: 'export-pack', projectDir: 'p', out: 'd', changesFrom: 'f' });
    expect(parseCommand('export-pack', ['p', '--out', 'd'])).toStrictEqual({ sub: 'export-pack', projectDir: 'p', out: 'd' });
  });

  const REFUSALS: readonly (readonly [readonly string[], string])[] = [
    [[], 'missing <projectDir>'],
    [['p'], 'missing --out <parentDir>'],
    [['p', 'q', '--out', 'o'], "unexpected argument 'q'"],
    [['p', '--out', 'o', '--zip'], "unknown option '--zip'"],
    [['p', '--out'], "option '--out' needs a value"],
    [['p', '--out', 'o', '--changes-from'], "option '--changes-from' needs a value"],
    [['p', '--out', 'o', '--changes-from', 'f', '--changes-from', 'g'], "option '--changes-from' is given more than once"],
  ];

  it.each(REFUSALS)('refuses %j: %s', (args, message) => {
    let thrown: unknown;
    try {
      parseCommand('export-pack', args);
    } catch (error) {
      thrown = error;
    }
    expect(thrown).toBeInstanceOf(UsageError);
    const error = thrown as UsageError;
    expect(error.usage).toBe(USAGE);
    expect(error.message).toBe(message);
  });

  it('EXPORT_PACK_USAGE is exported with the usage text', () => {
    expect(EXPORT_PACK_USAGE).toBe(USAGE);
  });
});
