// Text cleaning, subtitle cues and the SRT form (specs/krate-demo-phase15/plan.md section 3.4; FR-036 to FR-039).

import type { CueText } from './index.ts';
import type { RoleLimits } from './layout.ts';

/** FR-036, for every text of the video: no control character, no line break, single spaces, trimmed. */
export function cleanText(text: string): string {
  return text
    .replace(/[\p{Cc}--\p{White_Space}]/gv, '')
    .replace(/\p{White_Space}+/gu, ' ')
    .replace(/^ | $/g, ''); // not trim(), which also takes U+FEFF
}

/** Where the line that starts at `from` ends: at the last word that fits, or inside a word longer than a line. */
function lineEnd(chars: readonly string[], from: number, maxCharacters: number): number {
  const limit = from + maxCharacters;
  if (limit >= chars.length) return chars.length;
  const space = chars.lastIndexOf(' ', limit);
  return space > from ? space : limit;
}

/** Just after the last sentence end in the second half of the run, or the end of the run if there is none. */
function sentenceCut(chars: readonly string[], from: number, to: number): number {
  for (let at = to - 1; at - from >= (to - from) / 2; at -= 1) {
    if (/[.!?…]/.test(chars[at] ?? '') && chars[at + 1] === ' ') return at + 1;
  }
  return to;
}

/** Cues that touch and together cover the interval; an empty text gives none. `limits` are those of the canvas. */
export function makeCues(text: string, startMs: number, endMs: number, limits: RoleLimits): readonly CueText[] {
  const chars = Array.from(cleanText(text)); // code points, so no surrogate pair is cut
  const afterSpace = (at: number): number => (chars[at] === ' ' ? at + 1 : at);
  const cues: CueText[] = [];
  let from = 0;
  let cueStartMs = startMs;
  while (from < chars.length) {
    const run: { readonly from: number; readonly to: number }[] = [];
    let runEnd = from;
    while (run.length < limits.maxLines && runEnd < chars.length) {
      const lineFrom = afterSpace(runEnd);
      runEnd = lineEnd(chars, lineFrom, limits.maxCharacters);
      run.push({ from: lineFrom, to: runEnd });
    }
    const cut = sentenceCut(chars, from, runEnd);
    const lines = run
      .filter((line) => line.from < cut)
      .map((line) => chars.slice(line.from, Math.min(line.to, cut)).join(''));
    const cueEndMs = Math.round(startMs + ((endMs - startMs) * cut) / chars.length);
    cues.push({ startMs: cueStartMs, endMs: cueEndMs, lines });
    cueStartMs = cueEndMs;
    from = afterSpace(cut);
  }
  return cues;
}

/** `HH:MM:SS,mmm` */
function srtTime(ms: number): string {
  const two = (value: number): string => String(Math.floor(value)).padStart(2, '0');
  return `${two(ms / 3_600_000)}:${two((ms / 60_000) % 60)}:${two((ms / 1000) % 60)},${String(ms % 1000).padStart(3, '0')}`;
}

/** The SRT file: no byte order mark, lines end with `\n`. */
export function srtText(cues: readonly CueText[]): string {
  return cues
    .map((cue, index) =>
      `${String(index + 1)}\n${srtTime(cue.startMs)} --> ${srtTime(cue.endMs)}\n${cue.lines.join('\n')}\n`)
    .join('\n');
}
