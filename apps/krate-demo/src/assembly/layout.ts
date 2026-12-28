// Where the picture and the texts go on a canvas (specs/krate-demo-phase22/plan.md section 3.7; FR-055 to FR-059). A wide
// canvas has the layout of specs/krate-demo-phase15/spec.md DS7 and DS14, value for value. Pure.

import type { Placement, Size, TextRole } from './index.ts';

export interface RoleLimits { readonly size: number; readonly maxCharacters: number; readonly maxLines: number }
export interface CanvasLayout {
  readonly upright: boolean;
  /** Canvas pixels for one pixel of the design: height / 1080 on a wide canvas, width / 1080 on an upright one. */
  readonly scale: number;
  /** Sizes in design pixels. */
  readonly roles: Readonly<Record<TextRole, RoleLimits>>;
  /** The picture, and the middles of the two text bands for a recording of this size; canvas pixels. */
  places(video: Size): { readonly picture: Placement; readonly sectionTitleY: number; readonly subtitleY: number };
}

/** The shorter side of the canvas that the sizes and places below are for. */
const DESIGN_SIDE = 1080;

/** DS14 of Phase 15: the roles of a wide canvas; `maxCharacters` is the longest line. */
export const TEXT_ROLES: Readonly<Record<TextRole, RoleLimits>> = {
  opening_title: { size: 96, maxCharacters: 24, maxLines: 6 },
  section_title: { size: 38, maxCharacters: 64, maxLines: 2 },
  closing_line: { size: 56, maxCharacters: 40, maxLines: 2 },
  subtitle: { size: 40, maxCharacters: 42, maxLines: 2 },
};
const SECTION_TITLE_Y = 45;
const SUBTITLE_Y = 1035;

/** FR-056 */
const UPRIGHT_ROLES: Readonly<Record<TextRole, RoleLimits>> = {
  opening_title: { size: 72, maxCharacters: 18, maxLines: 8 },
  section_title: { size: 48, maxCharacters: 27, maxLines: 5 },
  closing_line: { size: 48, maxCharacters: 27, maxLines: 3 },
  subtitle: { size: 48, maxCharacters: 27, maxLines: 3 },
};
/** The heights of the bands directly above and below the picture of an upright canvas (FR-055). */
const TITLE_BAND = 240;
const SUBTITLE_BAND = 160;

/** Multiplied before it is divided, so an exact value stays exact. */
export function canvasPixels(design: number, canvas: Size): number {
  return (design * Math.min(canvas.width, canvas.height)) / DESIGN_SIDE;
}

const evenAtOrBelow = (value: number): number => 2 * Math.floor(value / 2);
/** A value exactly between two even numbers goes to the lower one. */
export const nearestEven = (value: number): number => 2 * Math.ceil(value / 2 - 0.5);

/**
 * The size of the whole picture in an area with even sides: its own proportions, enlarged in half steps only. The sizes
 * go to the nearest even number: rounded down, a reduced recording's width could be more than one pixel away from the
 * height's factor. They still fit, since the area's own sides are even.
 */
export function fitWhole(video: Size, area: Size): Size {
  // The smaller of the two fitting factors as a fraction, multiplied before it is divided, so an exact size stays exact.
  const widthLimits = area.width * video.height <= area.height * video.width;
  let num = widthLimits ? area.width : area.height;
  let den = widthLimits ? video.width : video.height;
  if (num >= den) {
    num = Math.floor((2 * num) / den);
    den = 2;
  }
  return { width: nearestEven((video.width * num) / den), height: nearestEven((video.height * num) / den) };
}

/** The picture's place on a wide canvas (DS7 of Phase 15), between two bands of a twelfth of the height. */
export function placePicture(video: Size, canvas: Size): Placement {
  const { width, height } = fitWhole(video, { width: canvas.width, height: (canvas.height * 10) / 12 });
  // The two bands are equally high, so the middle of the picture area is the middle of the canvas.
  return { x: evenAtOrBelow((canvas.width - width) / 2), y: evenAtOrBelow((canvas.height - height) / 2), width, height };
}

export function layoutOf(canvas: Size): CanvasLayout {
  const pixels = (design: number): number => canvasPixels(design, canvas);
  const upright = canvas.width <= canvas.height;
  return upright
    ? {
      upright, scale: pixels(1), roles: UPRIGHT_ROLES,
      places: (video) => {
        // The title band, the picture and the subtitle band are one block in the middle of the canvas.
        const room = canvas.height - pixels(TITLE_BAND + SUBTITLE_BAND);
        const { width, height } = fitWhole(video, { width: canvas.width, height: room });
        const y = evenAtOrBelow((room - height) / 2) + pixels(TITLE_BAND);
        return {
          picture: { x: evenAtOrBelow((canvas.width - width) / 2), y, width, height },
          sectionTitleY: y - pixels(TITLE_BAND / 2), subtitleY: y + height + pixels(SUBTITLE_BAND / 2),
        };
      },
    }
    : {
      upright, scale: pixels(1), roles: TEXT_ROLES,
      places: (video) => ({
        picture: placePicture(video, canvas), sectionTitleY: pixels(SECTION_TITLE_Y), subtitleY: pixels(SUBTITLE_Y),
      }),
    };
}
