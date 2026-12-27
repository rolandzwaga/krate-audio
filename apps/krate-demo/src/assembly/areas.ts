// The measured areas of one segment's recording (specs/krate-demo-phase23/plan.md section 3.8; FR-029).

import type { Area } from '../capture/area.ts';
import type { NeededArea } from '../validator/semantic-shots.ts';

/** The document (contracts/assembly/element-areas.schema.json). */
export interface ElementAreas {
  readonly schemaVersion: 1; readonly segmentId: string;
  readonly recording: { readonly sha256: string; readonly width: number; readonly height: number };
  readonly areas: readonly (NeededArea & Area)[];
}
