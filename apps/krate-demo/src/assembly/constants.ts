// The compositor's fixed values and the default settings (specs/krate-demo-phase15/spec.md DS10, DS14, FR-070; plan
// sections 3.3 to 3.9). Every one that shapes the video is written into the assembly; the renderer reads it there.

import type { EffectiveSettings, Size, TextRole } from './index.ts';

/** A neutral grey: the same code values in BT.601 and BT.709 (PD9). */
export const BACKGROUND = '#141414';
export const FONT = 'Segoe UI';
export const CRF = 18;
export const AUDIO_RATE = 48_000;
/** Bits per second. */
export const AUDIO_BIT_RATE = 256_000;

export const PREVIEW_SIZE: Size = { width: 960, height: 540 };
export const PREVIEW_FRAME_RATE = 30;

/** The fade in and the fade out of a section title. */
export const TITLE_FADE_MS = 200;
/** The plugin's level goes down in this time before speech and up again in `RAMP_UP_MS` after it. */
export const RAMP_DOWN_MS = 200;
export const RAMP_UP_MS = 500;
/** A pause in the speech shorter than this stays lowered. */
export const SHORT_PAUSE_MS = 1000;
/** The fade at both ends of every plugin part. */
export const JOIN_FADE_MS = 5;
export const MAX_STEM_GAIN_DB = 24;
/** How often the audio is encoded at most until its true peak is under the limit. */
export const MAX_ENCODES = 4;

/** The work folder of a render, relative to the project folder (PD10). */
export const WORK_DIR = 'render/.work';

/** DS14: `size` is for a canvas 1080 px high; `maxCharacters` is the longest line. */
export const TEXT_ROLES: Readonly<Record<TextRole,
  { readonly size: number; readonly maxCharacters: number; readonly maxLines: number }>> = {
  opening_title: { size: 96, maxCharacters: 24, maxLines: 6 },
  section_title: { size: 38, maxCharacters: 64, maxLines: 2 },
  closing_line: { size: 56, maxCharacters: 40, maxLines: 2 },
  subtitle: { size: 40, maxCharacters: 42, maxLines: 2 },
};

/** DS10. The default closing lines are the plugin's name and vendor, which only the metadata snapshot knows. */
export const DEFAULT_RENDER_SETTINGS: Omit<EffectiveSettings, 'closingLines'> = {
  openingTitleMs: 3000,
  closingCardMs: 4000,
  sectionTitleMs: 4000,
  drawSubtitles: true,
  voiceLevelDb: 0,
  pluginLevelDb: 0,
  loweringDb: 12,
  targetLufs: -14,
  truePeakDbtp: -1,
  output: { size: { width: 1920, height: 1080 }, frameRate: 60, codec: 'h264' },
};
