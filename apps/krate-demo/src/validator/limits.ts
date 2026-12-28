// DS15's limits: one flat constant of integers, so the report, FORMAT.md's table and the schema bounds compare key by
// key (specs/krate-demo-phase7/plan.md section 3.2). `referencesMax` bounds both `narration[].references` and
// `segments[].documentationReferences` (DS12: the same object form).

export const LIMITS = {
  fileBytesMax: 1_048_576, segmentsMin: 1, segmentsMax: 64, actionsPerSegmentMax: 512,
  targetDurationMsMin: 1000, targetDurationMsMax: 7_680_000, segmentDurationMsMin: 1000, segmentDurationMsMax: 120_000,
  runDurationMsMax: 7_680_000, waitMsMin: 1, waitMsMax: 60_000, rampDurationMsMin: 10, rampDurationMsMax: 60_000,
  sweepDurationMsMin: 100, sweepDurationMsMax: 60_000, sweepHalfCyclesMin: 1, sweepHalfCyclesMax: 64,
  noteDurationMsMin: 10, noteDurationMsMax: 60_000, chordNotesMin: 1, chordNotesMax: 16, playEventsMax: 4096,
  settleMs: 300, simultaneousParametersMax: 4, simultaneousWindowMs: 500, audibleWindowMs: 1000,
  releaseAllowanceMs: 2000, runDiffersFromTargetPercent: 25, titleMax: 128, purposeMax: 512, narrationTextMin: 1,
  narrationTextMax: 2000, pronunciationHintsMax: 32, pronunciationKeyMax: 64, pronunciationValueMax: 128,
  deliveryNotesMax: 512, referencesMax: 16, needsReviewReasonMax: 512, markersPerSegmentMax: 64, reportFindingsMax: 200,
} as const;
export type Limits = typeof LIMITS;
