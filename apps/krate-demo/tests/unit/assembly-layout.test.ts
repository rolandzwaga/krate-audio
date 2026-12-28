// The canvas layout, wide and upright (specs/krate-demo-phase22/spec.md FR-055 to FR-059, SC-018; plan section 3.7;
// tasks.md T036). The places are written out here; the rectangles are computed from the assembly alone.

import { describe, expect, it } from 'vitest';

import { buildAssembly } from '../../src/assembly/build.ts';
import type { Assembly, DrawnText, Placement, Size, TextRole } from '../../src/assembly/index.ts';
import { fitWhole, layoutOf, placePicture } from '../../src/assembly/layout.ts';
import { inputFromParts } from '../helpers/random-fit.ts';

const PORTRAIT: Size = { width: 1080, height: 1920 };
const SQUARE: Size = { width: 1080, height: 1080 };
const FULL_HD: Size = { width: 1920, height: 1080 };
const CANVASES: readonly Size[] = [
  { width: 1280, height: 720 }, FULL_HD, { width: 2560, height: 1440 }, PORTRAIT, SQUARE,
];

const E960: Size = { width: 960, height: 600 };
const E1100: Size = { width: 1100, height: 760 };
const E1280: Size = { width: 1280, height: 800 };
const E940: Size = { width: 940, height: 608 };
const E800: Size = { width: 800, height: 1035 };
const E1000: Size = { width: 1000, height: 830 };
/** The editor sizes of P15 SC-010. */
const EDITORS: readonly Size[] = [E960, E1100, E1280, E940, E800, E1000];
/** Shown two times enlarged on both upright canvases. */
const SMALL: Size = { width: 500, height: 300 };

const nameOf = ({ width, height }: Size): string => `${String(width)} x ${String(height)}`;
const isUpright = ({ width, height }: Size): boolean => width <= height;

/** The editor, its picture as x, y, width and height, and the space above and below the block. */
type Row = readonly [Size, readonly [number, number, number, number], readonly [number, number]];
const PORTRAIT_ROWS: readonly Row[] = [
  [E960, [60, 700, 960, 600], [460, 460]],
  [E1100, [0, 626, 1080, 746], [386, 388]],
  [E1280, [0, 662, 1080, 674], [422, 424]],
  [E940, [70, 696, 940, 608], [456, 456]],
  [E800, [140, 482, 800, 1034], [242, 244]],
  [E1000, [40, 584, 1000, 830], [344, 346]],
  [SMALL, [40, 700, 1000, 600], [460, 460]],
];
const SQUARE_ROWS: readonly Row[] = [
  [E960, [60, 280, 960, 600], [40, 40]],
  [E1100, [48, 240, 984, 680], [0, 0]],
  [E1280, [0, 242, 1080, 674], [2, 4]],
  [E940, [70, 276, 940, 608], [36, 36]],
  [E800, [276, 240, 526, 680], [0, 0]],
  [E1000, [130, 240, 820, 680], [0, 0]],
  [SMALL, [40, 280, 1000, 600], [40, 40]],
];
const UPRIGHT_ROWS = [[PORTRAIT, PORTRAIT_ROWS], [SQUARE, SQUARE_ROWS]] as const;

/** Longer than three lines of 27, so a cue on an upright canvas can fill all three. */
const SENTENCE = 'the filter opens slowly while its envelope follows and the low voice comes back again. ';
/** Clean text of exactly `length` characters, in words of at most 9. */
function words(length: number): string {
  const text = SENTENCE.repeat(Math.ceil(length / SENTENCE.length)).slice(0, length);
  return text.endsWith(' ') ? `${text.slice(0, -1)}.` : text;
}

/** One segment for each editor size; each has a narration of 2000 characters and a title of 1 or 128. */
function assemblyOn(canvas: Size): Assembly {
  const titles = ['W', words(128), 'W'.repeat(128)];
  const input = inputFromParts(EDITORS.map((videoSize, i) => ({
    videoSize, title: titles[i % titles.length] ?? '', text: words(2000), contentSamples: 2_880_000, voiceMs: 59_000,
    gapMs: 500,
  })), 700, {
    settings: {
      closingLines: [words(80), 'W'.repeat(80), words(80), 'W'.repeat(80)], sectionTitleMs: 10_000,
      output: { size: canvas, frameRate: 30, codec: 'h264' },
    },
  });
  return buildAssembly({ ...input, demo: { ...input.demo, title: words(128) } });
}

interface Rectangle { readonly left: number; readonly top: number; readonly right: number; readonly bottom: number }

/** As P15 counts: one em, 0.75 of the font size, for each character, and a line as high as the font size. */
function rectangleOf({ x, y, size, lines }: DrawnText): Rectangle {
  const width = Math.max(...lines.map((line) => Array.from(line).length)) * 0.75 * size;
  const height = lines.length * size;
  return { left: x - width / 2, right: x + width / 2, top: y - height / 2, bottom: y + height / 2 };
}
const meets = (a: Rectangle, p: Placement): boolean =>
  a.left < p.x + p.width && a.right > p.x && a.top < p.y + p.height && a.bottom > p.y;

describe('upright places and roles (FR-055, FR-056)', () => {
  it.each(UPRIGHT_ROWS.flatMap(([canvas, rows]) => rows.map(([video, picture, space]) => ({
    name: `${nameOf(video)} on ${nameOf(canvas)}`, canvas, video, picture, space,
  }))))('$name', ({ canvas, video, picture: [x, y, width, height], space: [above, below] }) => {
    const places = layoutOf(canvas).places(video);
    expect(places.picture).toEqual({ x, y, width, height });

    // The bands of 240 and 160 px touch the picture, and the texts are in their middles.
    expect(places.sectionTitleY).toBe(y - 120);
    expect(places.subtitleY).toBe(y + height + 80);
    expect(y - 240).toBe(above);
    expect(canvas.height - (y + height + 160)).toBe(below);
    expect([0, 2]).toContain(below - above);
  });

  it.each([PORTRAIT, SQUARE])('the roles on $width x $height', (canvas) => {
    const layout = layoutOf(canvas);
    expect(layout).toMatchObject({ upright: true, scale: 1 });
    expect(layout.roles).toEqual({
      opening_title: { size: 72, maxCharacters: 18, maxLines: 8 },
      section_title: { size: 48, maxCharacters: 27, maxLines: 5 },
      closing_line: { size: 48, maxCharacters: 27, maxLines: 3 },
      subtitle: { size: 48, maxCharacters: 27, maxLines: 3 },
    });
  });

  it.each([PORTRAIT, SQUARE])('the cards are centred on $width x $height', (canvas) => {
    const { texts } = assemblyOn(canvas);
    expect(texts.filter((t) => t.role === 'opening_title').map(({ x, y, size }) => [x, y, size]))
      .toEqual([[540, canvas.height / 2, 72]]);

    const closing = texts.filter((t) => t.role === 'closing_line');
    expect(closing.map(({ x, size }) => [x, size])).toEqual(Array.from({ length: 4 }, () => [540, 48]));
    const rectangles = closing.map(rectangleOf);
    expect(((rectangles[0]?.top ?? NaN) + (rectangles.at(-1)?.bottom ?? NaN)) / 2).toBeCloseTo(canvas.height / 2, 6);
  });
});

describe('a wide canvas keeps the values of P15 (FR-059)', () => {
  it.each([
    { canvas: { width: 1280, height: 720 }, scale: 2 / 3, sectionTitleY: 30, subtitleY: 690,
      picture: { x: 160, y: 60, width: 960, height: 600 } },
    { canvas: FULL_HD, scale: 1, sectionTitleY: 45, subtitleY: 1035,
      picture: { x: 240, y: 90, width: 1440, height: 900 } },
    { canvas: { width: 2560, height: 1440 }, scale: 4 / 3, sectionTitleY: 60, subtitleY: 1380,
      picture: { x: 320, y: 120, width: 1920, height: 1200 } },
  ])('$canvas.width x $canvas.height', ({ canvas, scale, sectionTitleY, subtitleY, picture }) => {
    const layout = layoutOf(canvas);
    expect(layout.upright).toBe(false);
    expect(layout.scale).toBeCloseTo(scale, 12);
    expect(layout.roles).toEqual({
      opening_title: { size: 96, maxCharacters: 24, maxLines: 6 },
      section_title: { size: 38, maxCharacters: 64, maxLines: 2 },
      closing_line: { size: 56, maxCharacters: 40, maxLines: 2 },
      subtitle: { size: 40, maxCharacters: 42, maxLines: 2 },
    });
    expect(layout.places(E960)).toEqual({ picture, sectionTitleY, subtitleY });
    // The bands do not move with the recording.
    for (const video of [...EDITORS, SMALL]) {
      expect(layout.places(video)).toEqual({ picture: placePicture(video, canvas), sectionTitleY, subtitleY });
    }
  });
});

describe('fitWhole', () => {
  it.each([
    ['reduced by the height', E800, { width: 1080, height: 680 }, { width: 526, height: 680 }],
    ['reduced by the width', { width: 2400, height: 700 }, { width: 1920, height: 900 }, { width: 1920, height: 560 }],
    ['not enlarged by less than a half', E960, { width: 1430, height: 900 }, E960],
    ['enlarged in half steps', E960, { width: 1500, height: 950 }, { width: 1440, height: 900 }],
  ])('%s', (_name, video, area, size) => {
    expect(fitWhole(video, area)).toEqual(size);
  });
});

describe.each(CANVASES.map((canvas) => ({ name: nameOf(canvas), canvas })))('SC-018 on $name', ({ canvas }) => {
  const pictureOf = ({ pieces }: Assembly) => pieces.flatMap((p) => (p.kind === 'card' ? [] : [p]));

  it('the picture is whole and keeps its proportions', () => {
    const placements = [...new Map(pictureOf(assemblyOn(canvas)).map((p) => [p.file, p.placement])).values()];
    expect(placements).toHaveLength(EDITORS.length);
    const areaHeight = isUpright(canvas) ? canvas.height - 400 : (canvas.height * 5) / 6;
    for (const [i, { x, y, width, height }] of placements.entries()) {
      const video = EDITORS[i] ?? SMALL;
      const fits = Math.min(canvas.width / video.width, areaHeight / video.height);
      const factor = fits < 1 ? fits : Math.floor(2 * fits) / 2;
      expect(Math.abs(width - video.width * factor), nameOf(video)).toBeLessThanOrEqual(1);
      expect(Math.abs(height - video.height * factor), nameOf(video)).toBeLessThanOrEqual(1);
      expect([x, y, width, height].every((v) => v % 2 === 0 && v >= 0), nameOf(video)).toBe(true);
      expect(x + width).toBeLessThanOrEqual(canvas.width);
      expect(y + height).toBeLessThanOrEqual(canvas.height);
    }
  });

  it('no text meets the picture it is drawn with, or leaves the canvas (FR-058)', () => {
    const assembly = assemblyOn(canvas);
    const pictures = pictureOf(assembly);
    const drawn = new Map<TextRole, number>();
    for (const text of assembly.texts) {
      drawn.set(text.role, (drawn.get(text.role) ?? 0) + 1);
      const rectangle = rectangleOf(text);
      const what = `${text.role}: ${text.lines.join(' / ')}`;
      expect(rectangle.left, what).toBeGreaterThanOrEqual(0);
      expect(rectangle.top, what).toBeGreaterThanOrEqual(0);
      expect(rectangle.right, what).toBeLessThanOrEqual(canvas.width);
      expect(rectangle.bottom, what).toBeLessThanOrEqual(canvas.height);

      const shown = pictures.filter((p) => p.fromFrame < text.toFrame && p.fromFrame + p.frames > text.fromFrame);
      expect(shown.length > 0, what).toBe(text.role === 'section_title' || text.role === 'subtitle');
      expect(shown.filter((p) => meets(rectangle, p.placement)), what).toEqual([]);
    }
    expect(Object.fromEntries(drawn)).toEqual({
      opening_title: 1, section_title: EDITORS.length, subtitle: assembly.cues.length, closing_line: 4,
    });
  });

  it('the cues give the whole narration in the lines of this canvas, over the interval of the wide one (FR-057)', () => {
    const [maxCharacters, maxLines] = isUpright(canvas) ? [27, 3] : [42, 2];
    const assembly = assemblyOn(canvas);
    const wide = assemblyOn(FULL_HD);
    for (const i of EDITORS.keys()) {
      const cuesOf = ({ cues }: Assembly): Assembly['cues'] =>
        cues.filter((c) => c.narrationSegmentId === `narration-${String(i + 1)}`);
      const cues = cuesOf(assembly);
      expect(cues.flatMap((c) => c.lines).join(' ')).toBe(words(2000));
      expect(Math.max(...cues.flatMap((c) => c.lines.map((line) => line.length)))).toBeLessThanOrEqual(maxCharacters);
      expect(Math.max(...cues.map((c) => c.lines.length))).toBe(maxLines);
      expect([cues[0]?.startMs, cues.at(-1)?.endMs]).toEqual([cuesOf(wide)[0]?.startMs, cuesOf(wide).at(-1)?.endMs]);
    }
  });
});
