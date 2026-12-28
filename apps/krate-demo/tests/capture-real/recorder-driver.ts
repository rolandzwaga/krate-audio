// SC-021's driver (specs/krate-demo-phase9/tasks.md T041; plan.md section 7.3 row `capture-ffmpeg.test.ts`; FR-015):
// a Node process that records exactly as the controller does, through the production `RecorderLauncher`
// (`productionSeams.launchRecorder`, never detached) and `FfmpegRecording`, with `testsrc2` in place of `ddagrab`
// (no desktop). After the first progress report it prints `ffmpeg-pid <pid>` and keeps recording until it is killed;
// capture-ffmpeg.test.ts hard-kills it and checks that no FFmpeg survives. Never a gate case, never shipped.
//
// Usage: node tests/capture-real/recorder-driver.ts <absolute video path under os.tmpdir()>
// (Node v24 strips the types of a `.ts` file: https://nodejs.org/docs/latest-v24.x/api/typescript.html)

import { existsSync } from 'node:fs';
import * as path from 'node:path';

import { encoderArgs, FfmpegRecording, locateTools } from '../../src/capture/ffmpeg-recorder.ts';
import { productionSeams } from '../../src/capture/seams.ts';
import type { RecorderLauncher } from '../../src/capture/seams.ts';
import { systemClock } from '../../src/host/clock.ts';

/** The controller's defaults for a recorder (FR-012, FR-013, FR-014), generous for a first start of FFmpeg. */
const LIMITS = { startTimeoutMs: 30_000, quitGraceMs: 5_000, stallMs: 3_000, maxDropRatio: 0.001 };

function fail(message: string): never {
  process.stderr.write(`recorder-driver: ${message}\n`);
  process.exit(2);
}

const video = process.argv[2];
if (video === undefined || !path.isAbsolute(video)) fail('usage: recorder-driver.ts <absolute video path>');

const tools = locateTools({ ...process.env }, existsSync);
if ('missing' in tools) fail(tools.missing);

// The production launcher, unchanged; the wrapper only keeps the child's PID to print it.
let ffmpegPid: number | undefined;
const launch: RecorderLauncher = (exe, args, env) => {
  const child = productionSeams.launchRecorder(exe, args, env);
  ffmpegPid = child.pid;
  return child;
};

const args = ['-hide_banner', '-f', 'lavfi', '-i', 'testsrc2=s=320x240:r=60', ...encoderArgs(video)];
const recording = new FfmpegRecording(launch, systemClock, tools.ffmpeg, args, { ...process.env }, LIMITS,
  (category, message) => {
    process.stderr.write(`recorder-driver: ${category}: ${message}\n${recording.stderrTail}\n`);
    process.exitCode = 1;
  });

try {
  await recording.firstFrame;
} catch (error) {
  recording.kill();
  fail(`no first frame: ${(error as Error).message}`);
}
if (ffmpegPid === undefined) {
  recording.kill();
  fail('the recorder has no PID');
}
process.stdout.write(`ffmpeg-pid ${String(ffmpegPid)}\n`);
// The live child's pipes keep this process running until it is killed.
