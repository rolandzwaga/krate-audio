// The help text and the version line (plan §3.8; FR-060, FR-061; Phase 6 plan section 3.20 adds `metadata`).

import * as fs from 'node:fs';

export const HELP_TEXT = `krate-demo: replays a validated demonstration file on a real VST3 plugin and assembles the video.
It contains no AI: it calls no model and no speech service.

Usage: krate-demo <subcommand> [options]

  init <projectDir> --module <bundle.vst3>   create a demo project for one plugin bundle (step 1, select a plugin)
  metadata <projectDir> --host <exe> --sidecar <file>   generate or regenerate the plugin metadata snapshot
  export-pack <projectDir> --out <parentDir>   write the authoring pack an LLM writes demo.json from
  validate <projectDir>  validate demo.json and write validation/validation-report.json
  run <projectDir> --host <exe> [--dry-run] [--segment <id>]... [--resume]   validate demo.json, then replay it
  presentation <operation> <projectDir> --host <exe> [options]   run one operation of the plugin's Presentation API
  narration-script <projectDir> --out <dir>   write the narration script to record the voice files from
  import-voice <projectDir> --from <dir> [--confirm-text <id>]...   import the recorded voice files
  preview            render a preview (not implemented yet, roadmap Phase 15)
  export             render the final video (not implemented yet, roadmap Phase 15)
  status <projectDir>  report every artifact: current, modified, missing, stale or not-recorded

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
