// A `NarrationImporter` for the engine's tests (specs/krate-demo-phase14/plan.md section 7.1; tasks.md T002): the test
// gives the voice timings and the holds, nothing is read or written, and the calls of `voiceTimings` are counted. The
// default of `makeRunContext`, with every voice `missing`.

import type {
  NarrationImporter, NarrationProject, PlannedSegment, SegmentFacts, VoiceTiming, VoiceTimings,
} from '../../src/narration/index.ts';
import type { SegmentHold } from '../../src/validator/timeline.ts';

export interface FixtureImporterOptions {
  /** By demo segment ID; a segment without an entry is `missing`. */
  readonly voices?: VoiceTimings;
  /** The holds by demo segment ID. A segment with holds must have a `current` voice in `voices`. */
  readonly holds?: ReadonlyMap<string, readonly SegmentHold[]>;
  /** Members that replace the fixture's own, such as a real `planHolds`; `voiceTimings` stays counted. */
  readonly members?: Partial<Omit<NarrationImporter, 'component' | 'voiceTimings'>>;
}

export interface FixtureImporter extends NarrationImporter {
  /** How often `voiceTimings` was called. */
  readonly voiceTimingsCalls: number;
}

/** The segment's timing: `voice` with the given holds for a `current` voice, else `file`, `no_current_voice`. */
function planned(facts: SegmentFacts, voices: VoiceTimings, holds: readonly SegmentHold[]): PlannedSegment {
  const voice = voices.get(facts.id);
  if (voice === undefined) throw new Error(`fixtureImporter: no voice timing for segment ${facts.id}`);
  const base = {
    narrationSegmentId: voice.narrationSegmentId,
    voiceState: voice.state,
    holdPoints: facts.holdPoints.map((p) => ({ actionIndex: p.actionIndex, marker: p.marker })),
  };
  if (voice.state !== 'current') {
    if (holds.length > 0) throw new Error(`fixtureImporter: segment ${facts.id} has holds but no current voice`);
    return { segmentId: facts.id, timing: { ...base, source: 'file', reason: 'no_current_voice', holds: [] } };
  }
  if (voice.sha256 === undefined || voice.durationMs === undefined) {
    throw new Error(`fixtureImporter: the current voice of segment ${facts.id} needs sha256 and durationMs`);
  }
  return { segmentId: facts.id,
    timing: { ...base, voiceSha256: voice.sha256, voiceDurationMs: voice.durationMs, source: 'voice', holds } };
}

export function fixtureImporter(options: FixtureImporterOptions = {}): FixtureImporter {
  let calls = 0;
  const timingsOf = (project: NarrationProject): VoiceTimings => new Map(project.demo.segments.map((s) => {
    const missing: VoiceTiming = { narrationSegmentId: s.narrationSegmentId, demoSegmentId: s.id, state: 'missing' };
    return [s.id, options.voices?.get(s.id) ?? missing] as const;
  }));
  const notInFixture = (member: string) => (): Promise<never> =>
    Promise.reject(new Error(`fixtureImporter: ${member} is not part of this fixture`));

  return {
    component: 'narration',
    get voiceTimingsCalls() {
      return calls;
    },
    voiceTimings: (project) => {
      calls += 1;
      return Promise.resolve(timingsOf(project));
    },
    planHolds: options.members?.planHolds
      ?? ((segments, voices) => segments.map((s) => planned(s, voices, options.holds?.get(s.id) ?? []))),
    segmentResult: options.members?.segmentResult
      ?? ((project, segmentId, voices) => Promise.resolve(
        (voices ?? timingsOf(project)).get(segmentId)?.state === 'current' ? 'fits' : 'no_voice')),
    writeScript: options.members?.writeScript ?? notInFixture('writeScript'),
    importVoice: options.members?.importVoice ?? notInFixture('importVoice'),
    fit: options.members?.fit ?? notInFixture('fit'),
    buildNarrationTrack: options.members?.buildNarrationTrack ?? notInFixture('buildNarrationTrack'),
    writeTrackTo: options.members?.writeTrackTo ?? notInFixture('writeTrackTo'),
    readiness: options.members?.readiness ?? notInFixture('readiness'),
  };
}
