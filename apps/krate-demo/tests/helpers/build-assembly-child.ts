// `krate-demo export <projectDir>` with the fake FFmpeg, in a process of its own (specs/krate-demo-phase15/tasks.md
// T063): `node build-assembly-child.ts <projectDir>`. The parent has built the project and gives the environment. Nothing
// here may import `vitest`, so not tests/helpers/assembly-project.ts either: it does, through engine-run-context.ts.

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { exportCommand } from '../../src/cli/export.ts';
import { fakeFfmpeg } from './fake-ffmpeg.ts';

process.exitCode = await exportCommand(process.argv.slice(2), {
  cwd: process.cwd(),
  env: process.env,
  stdout: (text) => {
    process.stdout.write(text);
  },
  stderr: (text) => {
    process.stderr.write(text);
  },
}, { createCompositor: () => createVideoCompositor({ run: fakeFfmpeg().run }) });
