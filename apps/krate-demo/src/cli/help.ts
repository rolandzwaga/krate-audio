// The help text and the version line (plan §3.8; FR-060, FR-061; Phase 6 plan section 3.20 adds `metadata`).

import * as fs from 'node:fs';

export const HELP_TEXT = `krate-demo: replays a validated demonstration file on a real VST3 plugin and assembles the video.
It contains no AI: it calls no model and no speech service.

Usage: krate-demo <subcommand> [options]

  init <projectDir> --module <bundle.vst3>   create a demo project for one plugin bundle (step 1)
  metadata <projectDir> --host <exe> --sidecar <file>   generate or regenerate the plugin metadata snapshot (step 1)
  export-pack <projectDir> --out <parentDir> [--changes-from <old snapshot>]   write the authoring pack an LLM writes demo.json from; with --changes-from it also lists what changed since that snapshot (step 1)
  validate <projectDir>  print the outline, validate demo.json and write validation/validation-report.json (steps 5 and 6)
  run <projectDir> --host <exe> [--dry-run] [--segment <id>]... [--resume]   validate demo.json, then replay it (step 7; with --segment also step 10)
  presentation <operation> <projectDir> --host <exe> [options]   run one operation of the plugin's Presentation API
  narration-script <projectDir> --out <dir>   write the narration script to record the voice files from (step 8)
  import-voice <projectDir> --from <dir> [--confirm-text <id>]...   import the recorded voice files (step 8; also step 10)
  preview <projectDir>  render a small preview, also while voice files are missing (step 9)
  export <projectDir> [--preset <id>]  render the final video with subtitles and chapters, or with --preset the video for one destination (step 10)
  catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...   list what changed between two metadata snapshots and which demo files use it
  status <projectDir>  report every artifact: current, modified, missing, stale or not-recorded

The ten steps, from the plugin to the video: GUIDE.md, beside krate-demo.cmd.

Outside the application (plan section 15, steps 2 to 5): provide the manual, choose the demonstration type and
approximate duration, generate the draft plan, review and edit it. An LLM of your choice writes demo.json from the
authoring pack and the manual; krate-demo calls no model.

  --help       this text
  --version    the krate-demo version
`;

/** The `version` of this package's package.json, read when asked (no other command reads it). */
export function packageVersion(): string {
  const pkg: unknown = JSON.parse(fs.readFileSync(new URL('../../package.json', import.meta.url), 'utf8'));
  if (typeof pkg !== 'object' || pkg === null || !('version' in pkg) || typeof pkg.version !== 'string') {
    throw new Error('krate-demo: package.json has no string version');
  }
  return pkg.version;
}
