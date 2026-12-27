// The production video compositor (specs/krate-demo-phase15/plan.md section 3.1): `VideoCompositor` over the module
// functions of this directory, with their seams.

import { systemClock } from '../host/clock.ts';
import type { Clock } from '../host/clock.ts';
import { buildAssembly } from './build.ts';
import { staleArtifacts } from './configuration.ts';
import { nodeRenderFs } from './deps.ts';
import type { RenderFs } from './deps.ts';
import { runTool } from './ffmpeg.ts';
import type { RunTool } from './ffmpeg.ts';
import type { VideoCompositor } from './index.ts';
import { renderAssembly } from './render.ts';
import { planThumbnail, renderThumbnail } from './thumbnail.ts';

/** `deps` is for tests: no command, project file or environment variable can reach it. */
export function createVideoCompositor(
  deps?: { readonly run?: RunTool; readonly clock?: Clock; readonly fs?: RenderFs },
): VideoCompositor {
  const run = deps?.run ?? runTool;
  const clock = deps?.clock ?? systemClock;
  const fs = deps?.fs ?? nodeRenderFs;
  return {
    component: 'assembly',
    build: (input) => buildAssembly(input),
    render: (job) => renderAssembly(job, { run, clock, fs }),
    staleArtifacts: (recorded, now) => staleArtifacts(recorded, now),
    planThumbnail: (input) => planThumbnail(input),
    renderThumbnail: (job) => renderThumbnail(job, { run, clock, fs }),
  };
}
