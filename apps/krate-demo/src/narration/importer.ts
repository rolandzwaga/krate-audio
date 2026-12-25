// The production narration importer (specs/krate-demo-phase14/plan.md section 3.1): `NarrationImporter` over the
// module functions of this directory, with their seams. The engine loads this module by `import()` only
// (src/engine/defaults.ts, FR-026).

import { VOICE_FIRST } from './constants.ts';
import { runAudioTool } from './decode.ts';
import type { RunAudioTool } from './decode.ts';
import { fitNarration, segmentResult } from './fit.ts';
import { planLiveHolds } from './holds.ts';
import { importVoice } from './import.ts';
import type { NarrationImporter, VoiceTiming } from './index.ts';
import { readiness } from './readiness.ts';
import { writeScript } from './script.ts';
import { buildNarrationTrack, writeTrackTo } from './track.ts';
import { voiceStates } from './voice-asset.ts';
import { nodeNarrationFs } from './wav-writer.ts';
import type { NarrationFs } from './wav-writer.ts';

/** `voiceFirst` is for tests: no command, project file or demo file can reach it (FR-047). */
export function createNarrationImporter(
  deps?: { readonly runTool?: RunAudioTool; readonly fs?: NarrationFs; readonly voiceFirst?: boolean },
): NarrationImporter {
  const runTool = deps?.runTool ?? runAudioTool;
  const fs = deps?.fs ?? nodeNarrationFs;
  const voiceFirst = deps?.voiceFirst ?? VOICE_FIRST;
  return {
    component: 'narration',
    writeScript: (project, outDir) => writeScript(project, outDir, fs),
    importVoice: (project, options) => importVoice(project, options, { runTool, fs }),
    async voiceTimings(project) {
      const timings = new Map<string, VoiceTiming>();
      for (const [segmentId, state] of await voiceStates(project)) {
        // The timing without the voice record, which stays inside this directory.
        timings.set(segmentId, {
          narrationSegmentId: state.narrationSegmentId,
          demoSegmentId: state.demoSegmentId,
          state: state.state,
          ...(state.reason === undefined ? {} : { reason: state.reason }),
          ...(state.sha256 === undefined ? {} : { sha256: state.sha256 }),
          ...(state.durationMs === undefined ? {} : { durationMs: state.durationMs }),
        });
      }
      return timings;
    },
    planHolds: (segments, voices) => planLiveHolds(segments, voices, { voiceFirst }),
    segmentResult: (project, segmentId, voices) => segmentResult(project, segmentId, voices, voiceFirst),
    fit: (project) => fitNarration(project, voiceFirst),
    buildNarrationTrack: (project, fit) => buildNarrationTrack(project, fit, fs),
    writeTrackTo: (project, fit, file) => writeTrackTo(project.pm.projectDir, fit, file, fs),
    readiness: (project) => readiness(project, voiceFirst),
  };
}
