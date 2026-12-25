// SC-021's parse half: the arguments of `krate-demo presentation` through `parseCommand` (specs/krate-demo-phase12/plan.md
// section 3.14, the option table; spec FR-054 to FR-056; tasks.md T042). That a refusal exits 2 is asked of the command
// itself, with a launcher that must never be used; what a well-formed command does is presentation-cli.test.ts's.

import { describe, expect, it } from 'vitest';

import { presentationCommand } from '../../src/cli/presentation.ts';
import type { CliIo } from '../../src/cli/run.ts';
import { parseCommand } from '../../src/cli/usage.ts';

// The test's own copy of the usage text and of the eight (plan section 3.14, roadmap table).
const USAGE = `Usage: krate-demo presentation <operation> <projectDir> --host <krate_demo_host.exe>
  [--element <id>] [--action <action>] [--style <style>] [--duration-ms <n>] [--timeout-ms <n>] [--hold-ms <n>]
  [--change <element>:<property>=<true|false>]... [--operation-id <id>] [--before <step>]...`;
const EIGHT = [
  'get_presentation_schema', 'get_presentation_state', 'get_presentation_capabilities', 'perform_presentation_action',
  'set_presentation_state', 'wait_for_presentation_operation', 'clear_all_highlights', 'reset_presentation_state',
];

const ELEMENT = 'filter.cutoff_control';
const HIGHLIGHT = ['--element', ELEMENT, '--action', 'highlight'];
const CHANGE = ['--change', `${ELEMENT}:highlighted=true`];
const BEFORE = ['--before', `perform_presentation_action:${ELEMENT}:highlight`];

function commandLine(operation: string, ...options: readonly string[]): string[] {
  return [operation, 'p', '--host', 'h.exe', ...options];
}

const BASE = { sub: 'presentation', projectDir: 'p', host: 'h.exe', timeoutMs: 5000, before: [] };

describe('SC-021 presentation usage: what each operation takes', () => {
  // [args, what the parser adds to BASE]
  const ACCEPTED: readonly (readonly [readonly string[], Readonly<Record<string, unknown>>])[] = [
    [commandLine('get_presentation_schema'), { operation: 'get_presentation_schema' }],
    [commandLine('get_presentation_capabilities'), { operation: 'get_presentation_capabilities' }],
    [commandLine('get_presentation_state'), { operation: 'get_presentation_state' }],
    [commandLine('get_presentation_state', '--element', ELEMENT, '--hold-ms', '1'),
      { operation: 'get_presentation_state', elementId: ELEMENT, holdMs: 1 }],
    [commandLine('perform_presentation_action', ...HIGHLIGHT),
      { operation: 'perform_presentation_action', elementId: ELEMENT, action: 'highlight' }],
    [commandLine('perform_presentation_action', ...HIGHLIGHT, '--style', 'demo_outline', '--duration-ms', '600000',
      '--hold-ms', '60000', '--timeout-ms', '60000'),
    { operation: 'perform_presentation_action', elementId: ELEMENT, action: 'highlight', style: 'demo_outline',
      durationMs: 600000, holdMs: 60000, timeoutMs: 60000 }],
    [commandLine('set_presentation_state', ...CHANGE, '--change', 'main.mod_tab:selected=true', '--change',
      'filter.type_popup:open=false', '--timeout-ms', '1'),
    { operation: 'set_presentation_state', timeoutMs: 1, changes: [
      { elementId: ELEMENT, property: 'highlighted', value: true },
      { elementId: 'main.mod_tab', property: 'selected', value: true },
      { elementId: 'filter.type_popup', property: 'open', value: false },
    ] }],
    [commandLine('clear_all_highlights', '--hold-ms', '20'), { operation: 'clear_all_highlights', holdMs: 20 }],
    [commandLine('reset_presentation_state'), { operation: 'reset_presentation_state' }],
    [commandLine('wait_for_presentation_operation', '--operation-id', '12'),
      { operation: 'wait_for_presentation_operation', operationId: 12 }],
    [commandLine('wait_for_presentation_operation', ...BEFORE, '--hold-ms', '5'),
      { operation: 'wait_for_presentation_operation', holdMs: 5, before: [
        { step: BEFORE[1], operation: 'perform_presentation_action', elementId: ELEMENT, action: 'highlight' },
      ] }],
    [commandLine('get_presentation_schema', '--before', 'clear_all_highlights', '--before', 'reset_presentation_state'),
      { operation: 'get_presentation_schema', before: [
        { step: 'clear_all_highlights', operation: 'clear_all_highlights' },
        { step: 'reset_presentation_state', operation: 'reset_presentation_state' },
      ] }],
  ];

  it.each(ACCEPTED)('accepts %j', (args, expected) => {
    expect(parseCommand('presentation', args)).toEqual({ ...BASE, ...expected });
  });

  it('takes 64 changes', () => {
    const args = commandLine('set_presentation_state', ...Array.from({ length: 64 }, () => CHANGE).flat());
    expect(parseCommand('presentation', args)).toMatchObject({ changes: { length: 64 } });
  });
});

/** Runs the command where nothing may start: exit code, stdout and stderr. */
async function refuse(args: readonly string[]): Promise<{ code: number; stdout: string; stderr: string }> {
  const out: string[] = [];
  const err: string[] = [];
  const io: CliIo = { cwd: 'no-such-directory', env: {}, stdout: (t) => out.push(t), stderr: (t) => err.push(t) };
  const code = await presentationCommand(args, io, {
    launcher: () => {
      throw new Error('a refused command started a host');
    },
  });
  return { code, stdout: out.join(''), stderr: err.join('') };
}

describe('SC-021 presentation usage: refusals exit 2', () => {
  /** A command line of each operation that is complete, so the added option is its only defect. */
  const COMPLETE: Readonly<Record<string, readonly string[]>> = {
    get_presentation_schema: [],
    get_presentation_capabilities: [],
    get_presentation_state: [],
    perform_presentation_action: HIGHLIGHT,
    set_presentation_state: CHANGE,
    clear_all_highlights: [],
    reset_presentation_state: [],
    wait_for_presentation_operation: ['--operation-id', '1'],
  };
  const VALUES: Readonly<Record<string, string>> = {
    element: ELEMENT, action: 'highlight', style: 'demo_focus', 'duration-ms': '100', change: CHANGE[1] ?? '',
    'operation-id': '1', 'hold-ms': '10',
  };
  /** Plan section 3.14's table, by operation; the operations it lists none for take only --timeout-ms and --before. */
  const TAKES: Readonly<Record<string, readonly string[]>> = {
    perform_presentation_action: ['element', 'action', 'style', 'duration-ms', 'hold-ms'],
    set_presentation_state: ['change', 'hold-ms'],
    get_presentation_state: ['element', 'hold-ms'],
    clear_all_highlights: ['hold-ms'],
    reset_presentation_state: ['hold-ms'],
    wait_for_presentation_operation: ['operation-id', 'hold-ms'],
  };
  const MISFITS = EIGHT.flatMap((operation) => Object.keys(VALUES)
    .filter((option) => TAKES[operation]?.includes(option) !== true)
    .map((option) => [operation, option] as const));

  it('the table leaves 43 options that do not fit', () => {
    // 8 operations x 7 options, less the 13 that the table gives.
    expect(MISFITS).toHaveLength(43);
  });

  it.each(MISFITS)('%s refuses --%s', async (operation, option) => {
    const result = await refuse(commandLine(operation, ...(COMPLETE[operation] ?? []), `--${option}`, VALUES[option] ?? ''));
    expect(result).toEqual({
      code: 2, stdout: '', stderr: `krate-demo presentation: option '--${option}' does not fit ${operation}\n${USAGE}\n`,
    });
  });

  // [args, what the first line must name]
  const REFUSED: readonly (readonly [readonly string[], string])[] = [
    [[], 'missing <operation>'],
    [['--host', 'h.exe'], 'missing <operation>'],
    [['get_presentation_schema', '--host', 'h.exe'], 'missing <projectDir>'],
    [['get_presentation_schema', 'p'], 'missing --host <exe>'],
    [commandLine('get_presentation_schema', 'q'), "unexpected argument 'q'"],
    [commandLine('get_presentation_schema', '--zoom', '2'), "unknown option '--zoom'"],
    [commandLine('get_presentation_schema', '--timeout-ms'), "option '--timeout-ms' needs a value"],
    [commandLine('perform_presentation_action', '--action', 'highlight'), 'missing --element <id>'],
    [commandLine('perform_presentation_action', '--element', ''), '--element'],
    [commandLine('perform_presentation_action', '--element', ELEMENT), 'missing --action <action>'],
    [commandLine('perform_presentation_action', '--element', ELEMENT, '--action', 'click'), "'click'"],
    [commandLine('perform_presentation_action', '--element', ELEMENT, '--action', 'select', '--style', 'demo_focus'),
      "option '--style' fits only the action highlight"],
    [commandLine('perform_presentation_action', '--element', ELEMENT, '--action', 'select', '--duration-ms', '5'),
      "option '--duration-ms' fits only the action highlight"],
    [commandLine('set_presentation_state'), 'missing --change'],
    [commandLine('set_presentation_state', ...Array.from({ length: 65 }, () => CHANGE).flat()), '65'],
    [commandLine('wait_for_presentation_operation'), '--operation-id'],
    [commandLine('wait_for_presentation_operation', '--operation-id', '1', '--hold-ms', '5'), '--hold-ms'],
    ...['0', '60001', '-1', '1.5', '1e3', 'soon'].flatMap((n): (readonly [readonly string[], string])[] => [
      [commandLine('clear_all_highlights', `--hold-ms=${n}`), '--hold-ms'],
      [commandLine('clear_all_highlights', `--timeout-ms=${n}`), '--timeout-ms'],
    ]),
    ...['0', '600001', '1.5'].map((n): readonly [readonly string[], string] =>
      [commandLine('perform_presentation_action', ...HIGHLIGHT, `--duration-ms=${n}`), '--duration-ms']),
    ...['0', '1.5', 'one', '9007199254740992'].map((n): readonly [readonly string[], string] =>
      [commandLine('wait_for_presentation_operation', `--operation-id=${n}`), '--operation-id']),
    ...['', ELEMENT, `${ELEMENT}:highlighted`, `${ELEMENT}:highlighted=`, `${ELEMENT}:highlighted=1`, `${ELEMENT}:visible=true`,
      `${ELEMENT}=true`, ':highlighted=true', `a:${ELEMENT}:highlighted=true`, 'main.mod_tab:selected=false']
      .map((change): readonly [readonly string[], string] =>
        [commandLine('set_presentation_state', `--change=${change}`), `'${change}'`]),
    ...['', 'perform_presentation_action', `perform_presentation_action:${ELEMENT}`, 'perform_presentation_action::highlight',
      `perform_presentation_action:${ELEMENT}:click`, `perform_presentation_action:${ELEMENT}:highlight:demo_focus`,
      'clear_all_highlights:now', 'set_presentation_state', 'get_presentation_state']
      .map((step): readonly [readonly string[], string] =>
        [commandLine('get_presentation_state', `--before=${step}`), `'${step}'`]),
  ];

  it.each(REFUSED)('refuses %j', async (args, named) => {
    const { code, stdout, stderr } = await refuse(args);
    expect(code).toBe(2);
    expect(stdout).toBe('');
    const [first, ...rest] = stderr.split('\n');
    expect(first?.startsWith('krate-demo presentation: ')).toBe(true);
    expect(first).toContain(named);
    expect(rest.join('\n')).toBe(`${USAGE}\n`);
  });

  it('an unknown operation lists the eight', async () => {
    const { code, stdout, stderr } = await refuse(commandLine('click_at'));
    expect(code).toBe(2);
    expect(stdout).toBe('');
    const first = stderr.split('\n')[0];
    expect(first).toContain("'click_at'");
    for (const operation of EIGHT) expect(first).toContain(operation);
  });
});
