import type { CaptureEvent, CaptureRecord, CaptureStatus, PreflightResult, TakeContent, TakeRequest, TakeStarted }
  from './types.ts';

/**
 * Capture controller: record plugin video and audio (roadmap component table, `Krate-demo-roadmap.md:261`). Built in
 * Phase 9: one take per demo segment, FFmpeg ddagrab of the editor's client rectangle, the host WAV, two sync slates,
 * the six verifications of plan §13.3, a versioned capture record.
 */
export interface CaptureController {
  readonly component: 'capture';
  preflight(env: NodeJS.ProcessEnv): Promise<PreflightResult>;
  start(take: TakeRequest): Promise<TakeStarted>;          // rejects CaptureTakeFailed (record) or CaptureRefusal
  finish(content: TakeContent): Promise<CaptureRecord>;    // resolves completed or failed; CaptureRefusal on misuse
  abort(reason: string): Promise<CaptureRecord>;           // any take state; `aborted` unless already failed; no take ⇒ CaptureRefusal `no_take` (A-10)
  status(): CaptureStatus;
  onEvent(listener: (event: CaptureEvent) => void): () => void;
}
export { createCaptureController } from './controller.ts';
export { CaptureRefusal, CaptureTakeFailed } from './errors.ts';
export { readCaptureRecord } from './record.ts';
export type { CaptureConfigurationInput, CaptureEvent, CaptureRecord, CaptureStatus, FailureCategory, PreflightResult,
  TakeContent, TakeRequest, TakeStarted } from './types.ts';
export type { CaptureSeams, FrameSource, MediaProbe, RecorderLauncher, RecorderProcessLike, ToolRunner } from './seams.ts';
