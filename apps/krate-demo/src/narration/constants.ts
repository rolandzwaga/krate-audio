// The narration's fixed values (specs/krate-demo-phase14/plan.md section 3.1; spec FR-045, FR-047). The first four
// change only by a user ruling. They judge no demo file, so they are not in LIMITS (src/validator/limits.ts).

/** `narrationGapMs`: the pause kept after each narration but the last. */
export const NARRATION_GAP_MS = 300;
/** `liveHoldMaxMs`: the time a recording may add at one hold point. */
export const LIVE_HOLD_MAX_MS = 10_000;
/** `freezeHoldMaxMs`: the time the finished picture may freeze at one hold point. */
export const FREEZE_HOLD_MAX_MS = 3_000;
/** Changes only by the user's ruling on lane C14 (SC-018). No command, project file or demo file reaches it. */
export const VOICE_FIRST = true;
/** Silence at either end of a voice file longer than this gives a warning (FR-013). */
export const SILENCE_WARNING_MS = 500;
/** -60 dBFS as an amplitude: the default `noise` of FFmpeg's silencedetect filter (FR-012). */
export const SILENCE_THRESHOLD = 0.001;
/** Decoded audio shorter than its declared length by more than this is `unreadable_audio` (FR-009). */
export const DECLARED_LENGTH_SLACK_MS = 100;
/** The time limit of one ffprobe or FFmpeg run (FR-011). */
export const TOOL_TIMEOUT_MS = 120_000;
/** The accepted extensions, in lower case, with the input format FFmpeg is told (DS2, FR-011). */
export const INPUT_FORMATS = { '.wav': 'wav', '.flac': 'flac', '.mp3': 'mp3', '.m4a': 'mov' } as const;
