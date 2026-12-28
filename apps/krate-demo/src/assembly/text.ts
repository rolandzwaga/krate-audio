// Line breaking, the drawn texts, and the two text files FFmpeg reads (specs/krate-demo-phase15/plan.md section 3.5;
// FR-031 to FR-035, FR-039, FR-065). Every text that arrives here is already cleaned (`cleanText`).

import { TITLE_FADE_MS } from './constants.ts';
import type { Assembly, AssemblyInput, Chapter, Cue, DrawnText, Format, TextRole } from './index.ts';
import { canvasPixels, layoutOf } from './layout.ts';
import { frameAt, recordingOf } from './timeline.ts';

/** Between two closing lines, in design pixels. */
const CLOSING_GAP = 28;

/** FR-034: breaks at words, and fills every line to its limit only if that needs too many lines. */
export function breakLines(text: string, maxCharacters: number, maxLines: number): readonly string[] {
  const chars = Array.from(text); // code points, so no surrogate pair is cut
  /** `lineEnd` gets the place just after the line's last possible character, and the line's start. */
  const linesBy = (lineEnd: (limit: number, from: number) => number): readonly string[] => {
    const lines: string[] = [];
    let from = 0;
    while (from < chars.length) {
      const limit = from + maxCharacters;
      const end = limit >= chars.length ? chars.length : lineEnd(limit, from);
      lines.push(chars.slice(from, end).join(''));
      from = chars[end] === ' ' ? end + 1 : end;
    }
    return lines;
  };

  const atWords = linesBy((limit, from) => {
    const space = chars.lastIndexOf(' ', limit);
    return space > from ? space : limit;
  });
  return atWords.length <= maxLines ? atWords : linesBy((limit) => (chars[limit - 1] === ' ' ? limit - 1 : limit));
}

export function layTexts(input: AssemblyInput, format: Format, cues: readonly Cue[]): readonly DrawnText[] {
  const { demo, fit: { items, durationMs }, settings } = input;
  const { openingTitleMs, sectionTitleMs, closingCardMs } = settings;
  const layout = layoutOf(format);
  const { roles, scale } = layout;
  const pixels = (design: number): number => canvasPixels(design, format);
  const middleY = format.height / 2;
  const placesOf = (segmentId: string) => layout.places(recordingOf(input, segmentId).videoSize);
  const texts: DrawnText[] = [];
  /** `y` is in canvas pixels, the times are the video's. */
  const add = (role: TextRole, lines: readonly string[], y: number, fromMs: number, toMs: number): void => {
    if (lines.length === 0) return; // the text was empty after cleaning
    texts.push({
      role, lines, x: format.width / 2, size: pixels(roles[role].size), y,
      fromFrame: frameAt(fromMs, format.frameRate), toFrame: frameAt(toMs, format.frameRate),
      fadeMs: role === 'section_title' ? TITLE_FADE_MS : 0,
    });
  };
  const broken = (role: TextRole, text: string): readonly string[] =>
    breakLines(text, roles[role].maxCharacters, roles[role].maxLines);

  if (openingTitleMs > 0) add('opening_title', broken('opening_title', demo.title), middleY, 0, openingTitleMs);

  if (sectionTitleMs > 0) {
    for (const [i, item] of items.entries()) {
      if (item.kind === 'gap') continue;
      const title = demo.segments.find((s) => s.id === item.segmentId)?.title ?? '';
      const endMs = Math.min(item.startMs + sectionTitleMs, items[i + 1]?.startMs ?? durationMs);
      add('section_title', broken('section_title', title), placesOf(item.segmentId).sectionTitleY,
        openingTitleMs + item.startMs, openingTitleMs + endMs);
    }
  }

  if (settings.drawSubtitles) {
    const subtitleYs = new Map(items.flatMap((item) => (item.kind === 'gap'
      ? [] : [[item.narration.narrationSegmentId, placesOf(item.segmentId).subtitleY] as const])));
    for (const { narrationSegmentId, lines, startMs, endMs } of cues) {
      const y = subtitleYs.get(narrationSegmentId);
      if (y === undefined) throw new Error(`no segment of narration ${narrationSegmentId}`);
      add('subtitle', lines, y, startMs, endMs);
    }
  }

  if (closingCardMs > 0) {
    const blocks = settings.closingLines
      .map((line) => broken('closing_line', line))
      .map((lines) => ({ lines, height: lines.length * roles.closing_line.size }));
    const height = blocks.reduce((sum, block) => sum + block.height + CLOSING_GAP, -CLOSING_GAP);
    const startMs = openingTitleMs + durationMs;
    let top = middleY / scale - height / 2; // design pixels
    for (const block of blocks) {
      add('closing_line', block.lines, pixels(top + block.height / 2), startMs, startMs + closingCardMs);
      top += block.height + CLOSING_GAP;
    }
  }
  return texts;
}

/**
 * `H:MM:SS.cc`, the middle of the frame before `frame` (PD5): a boundary written as the frame's own time could round to
 * the wrong side of it, since an ASS time has steps of 10 ms.
 */
function assTime(frame: number, frameRate: number): string {
  const hundredths = Math.max(0, Math.round(((frame - 0.5) * 100) / frameRate));
  const two = (value: number): string => String(Math.floor(value)).padStart(2, '0');
  const hours = String(Math.floor(hundredths / 360_000));
  return `${hours}:${two((hundredths / 6000) % 60)}:${two((hundredths / 100) % 60)}.${two(hundredths % 100)}`;
}

/** The ASS file. */
export function assText({ format, font, texts }: Pick<Assembly, 'font' | 'texts'> & {
  readonly format: Pick<Format, 'width' | 'height' | 'frameRate'>;
}): string {
  // White, regular, without outline, shadow or margins. Alignment 5 is the middle.
  const styles = new Map(texts.map(({ role, size }) => [role,
    `Style: ${role},${font},${String(size)},&H00FFFFFF,&H00FFFFFF,&H00000000,&H00000000,0,0,0,0,100,100,0,0,1,0,0,5,0,0,0,1`]));
  const events = texts.map(({ role, x, y, lines, fromFrame, toFrame, fadeMs }) => {
    const times = `${assTime(fromFrame, format.frameRate)},${assTime(toFrame, format.frameRate)}`;
    const fade = fadeMs > 0 ? `\\fad(${String(fadeMs)},${String(fadeMs)})` : '';
    const place = `{\\an5\\pos(${String(x)},${String(y)})${fade}}`;
    return `Dialogue: 0,${times},${role},,0,0,0,,${place}${lines.map(escapeAss).join('\\N')}`;
  });
  return [
    '[Script Info]',
    'ScriptType: v4.00+',
    `PlayResX: ${String(format.width)}`,
    `PlayResY: ${String(format.height)}`,
    'WrapStyle: 2',
    '',
    '[V4+ Styles]',
    'Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, '
      + 'StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding',
    ...styles.values(),
    '',
    '[Events]',
    'Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text',
    ...events,
    '',
  ].join('\n');
}

/** A `\` acts only together with the character after it, so an invisible U+2060 WORD JOINER goes between them. */
export function escapeAss(line: string): string {
  return line.replace(/[\\{}]/g, (char) => (char === '\\' ? '\\\u2060' : `\\${char}`));
}

/** The chapter file, in FFmpeg's `ffmetadata` format. */
export function chaptersText(chapters: readonly Chapter[]): string {
  return [
    ';FFMETADATA1',
    ...chapters.flatMap(({ title, startMs, endMs }) => [
      '[CHAPTER]', 'TIMEBASE=1/1000', `START=${String(startMs)}`, `END=${String(endMs)}`,
      `title=${title.replace(/[=;#\\]/g, '\\$&')}`,
    ]),
    '',
  ].join('\n');
}
