// The fake demo host as a real child process, for `host-fake-spawn.test.ts` (specs/krate-demo-phase5/plan.md section
// 7.3 "framing" row; tasks.md T005 item 8; T036 fills the body):
//   node tests/helpers/fake-host.ts [--protocol <n>] [--exit-on <method> <code>]
// It speaks the protocol over stdin / stdout through `FakeHostCore`. `--exit-on` answers the named method's request,
// then exits with `<code>`. Like the real host it exits 0 after `host.shutdown` and after stdin closes (plan 3.20).
// It writes no file and opens no connection.

import { createInterface } from 'node:readline';

import { FakeHostCore } from './fake-host-core.ts';

interface Args {
  protocol: number;
  exitOn: { method: string; code: number } | null;
}

function parseArgs(argv: readonly string[]): Args {
  const args: Args = { protocol: 1, exitOn: null };
  for (let i = 0; i < argv.length; i += 1) {
    if (argv[i] === '--protocol' && argv[i + 1] !== undefined) {
      args.protocol = Number(argv[i + 1]);
      i += 1;
    } else if (argv[i] === '--exit-on' && argv[i + 1] !== undefined && argv[i + 2] !== undefined) {
      args.exitOn = { method: argv[i + 1] ?? '', code: Number(argv[i + 2]) };
      i += 2;
    } else {
      throw new Error(`fake-host: unknown argument ${argv[i] ?? ''}`);
    }
  }
  return args;
}

function main(argv: readonly string[]): void {
  const args = parseArgs(argv);
  const core = new FakeHostCore({ protocol: args.protocol, pid: process.pid });
  let exiting = false;
  let exitCode: number | null = null;
  // The empty write's callback runs after every earlier write has been flushed to the pipe.
  const exitAfterFlush = (code: number): void => {
    if (exiting) return;
    exiting = true;
    core.stopHeartbeats();
    process.stdout.write('', () => process.exit(code));
  };
  const { exitOn } = args;
  if (exitOn !== null) {
    core.on(exitOn.method, () => {
      exitCode = exitOn.code;
      return 'auto';
    });
  }
  core.onExitRequest((code) => {
    exitAfterFlush(exitCode ?? code);
  });
  core.attach((line) => {
    process.stdout.write(`${line}\n`);
  });
  const input = createInterface({ input: process.stdin, crlfDelay: Infinity });
  input.on('line', (line) => {
    if (exiting) return;
    core.handleLine(line);
    if (exitCode !== null) exitAfterFlush(exitCode);
  });
  input.on('close', () => {
    if (exiting) return;
    core.stopHeartbeats();
    core.notify('host.exiting', { reason: 'stdin_closed' });
    exitAfterFlush(0);
  });
}

main(process.argv.slice(2));
