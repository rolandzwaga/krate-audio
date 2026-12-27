// The place of an element in the recorded picture, read from a dark and a light picture of it
// (specs/krate-demo-phase23/plan.md section 3.5; FR-027). Pure.

type Size = { readonly width: number; readonly height: number };

/** Whole pixels of the recorded picture. */
export interface Area { readonly x: number; readonly y: number; readonly width: number; readonly height: number }

export type AreaResult =
  | { readonly found: true; readonly area: Area }
  /** `why` names no place (FR-033). */
  | { readonly found: false; readonly why: 'no_filled_rectangle' | 'not_filled' | 'too_small' | 'wrong_size' };

/** Two luma pictures of `size`, limited range as FFmpeg's `extractplanes=y` gives them. */
export const findArea: (dark: Uint8Array, light: Uint8Array, size: Size) => AreaResult = () => {
  throw new Error('not implemented yet (T040)');
};
