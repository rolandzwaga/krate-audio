// The production seams of `openHost` and `createCapture` (specs/krate-demo-phase10/plan.md sections 3.1 "Defaults
// (production)", 3.11, PD7): each loads its module by `import()` (src/host/adapter.ts, src/capture/controller.ts) only
// when called, after stage 1 has passed, so the engine's static import graph reaches neither. Types only at load.
// Signatures frozen by tasks.md T002; bodies are T050's. `createNarration` is the engine's one value import from
// src/narration/ and is lazy for the same reason (specs/krate-demo-phase14/spec.md FR-026).

import type { CaptureController } from '../capture/index.ts';
import type { HostAdapter, HostSessionOptions } from '../host/index.ts';
import type { NarrationImporter } from '../narration/index.ts';

/** `openHostSession` (src/host/adapter.ts), loaded on the first call. */
export async function openHost(options: HostSessionOptions): Promise<HostAdapter> {
  const { openHostSession } = await import('../host/adapter.ts');
  return openHostSession(options);
}

/** `createCaptureController()` (src/capture/controller.ts) with its production seams, loaded on the first call. */
export async function createCapture(): Promise<CaptureController> {
  const { createCaptureController } = await import('../capture/controller.ts');
  return createCaptureController();
}

/** `createNarrationImporter()` (src/narration/importer.ts) with its production seams, loaded on the first call. */
export async function createNarration(): Promise<NarrationImporter> {
  const { createNarrationImporter } = await import('../narration/importer.ts');
  return createNarrationImporter();
}
