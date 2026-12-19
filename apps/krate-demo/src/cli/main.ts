// The entry `npm run krate-demo` starts (`node src/cli/main.ts`, plan §3.8).

import { readlineLines } from './run-command.ts';
import { runCli } from './run.ts';

process.exitCode = await runCli(process.argv.slice(2), {
  cwd: process.cwd(),
  env: process.env,
  stdout: (t) => {
    process.stdout.write(t);
  },
  stderr: (t) => {
    process.stderr.write(t);
  },
  stdinLines: () => readlineLines(process.stdin),
});
