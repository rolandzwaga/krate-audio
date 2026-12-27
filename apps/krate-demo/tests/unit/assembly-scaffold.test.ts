// The assembly scaffold (specs/krate-demo-phase15/tasks.md T003): the constants of plan sections 3.3 to 3.9 and of DS10
// and DS14 (FR-070), the compositor's form (plan section 3.1), its error type (section 3.12) and the file seam
// `nodeRenderFs` (tasks.md correction 2). The thumbnail's two operations and the two constants of a published video are
// specs/krate-demo-phase22/tasks.md T023.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, expectTypeOf, it } from 'vitest';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import {
  AAC_PRIMING_SAMPLES, AUDIO_BIT_RATE, AUDIO_RATE, BACKGROUND, CRF, DEFAULT_RENDER_SETTINGS, FONT, JOIN_FADE_MS,
  MAX_ENCODES, MAX_STEM_GAIN_DB, PREVIEW_FRAME_RATE, PREVIEW_SIZE, PUBLISH_WORK_DIR, RAMP_DOWN_MS, RAMP_UP_MS,
  SHORT_PAUSE_MS, TITLE_FADE_MS, WORK_DIR,
} from '../../src/assembly/constants.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { RenderFs } from '../../src/assembly/deps.ts';
import { AssemblyError } from '../../src/assembly/errors.ts';
import { TEXT_ROLES } from '../../src/assembly/layout.ts';
import type { FsOps } from '../../src/project/fs-ops.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

describe('the assembly scaffold', () => {
  const temp = useTempDir('krate-demo-p15-scaffold-');

  it('the constants', () => {
    expect(BACKGROUND).toBe('#141414');
    expect(FONT).toBe('Segoe UI');
    expect(CRF).toBe(18);
    expect(AUDIO_RATE).toBe(48_000);
    expect(AUDIO_BIT_RATE).toBe(256_000);
    expect(PREVIEW_SIZE).toEqual({ width: 960, height: 540 });
    expect(PREVIEW_FRAME_RATE).toBe(30);
    expect(TITLE_FADE_MS).toBe(200);
    expect(RAMP_DOWN_MS).toBe(200);
    expect(RAMP_UP_MS).toBe(500);
    expect(SHORT_PAUSE_MS).toBe(1000);
    expect(JOIN_FADE_MS).toBe(5);
    expect(MAX_STEM_GAIN_DB).toBe(24);
    expect(MAX_ENCODES).toBe(4);
    expect(WORK_DIR).toBe('render/.work');
    // Phase 22, plan sections 3.8 and 3.9.
    expect(AAC_PRIMING_SAMPLES).toBe(1024);
    expect(PUBLISH_WORK_DIR).toBe('publish/.work');
    // DS14
    expect(TEXT_ROLES).toEqual({
      opening_title: { size: 96, maxCharacters: 24, maxLines: 6 },
      section_title: { size: 38, maxCharacters: 64, maxLines: 2 },
      closing_line: { size: 56, maxCharacters: 40, maxLines: 2 },
      subtitle: { size: 40, maxCharacters: 42, maxLines: 2 },
    });
    // DS10; the default closing lines come from the snapshot, so they have no constant.
    expect(DEFAULT_RENDER_SETTINGS).toEqual({
      openingTitleMs: 3000, closingCardMs: 4000, sectionTitleMs: 4000, drawSubtitles: true,
      voiceLevelDb: 0, pluginLevelDb: 0, loweringDb: 12, targetLufs: -14, truePeakDbtp: -1,
      output: { size: { width: 1920, height: 1080 }, frameRate: 60, codec: 'h264' },
    });
  });

  it('the compositor has its component name and five operations', () => {
    const compositor = createVideoCompositor();
    expect(compositor.component).toBe('assembly');
    expect(Object.keys(compositor).sort()).toEqual([
      'build', 'component', 'planThumbnail', 'render', 'renderThumbnail', 'staleArtifacts',
    ]);
    for (const operation of [
      typeof compositor.build, typeof compositor.render, typeof compositor.staleArtifacts,
      typeof compositor.planThumbnail, typeof compositor.renderThumbnail,
    ]) {
      expect(operation).toBe('function');
    }
  });

  it('an AssemblyError carries its code', () => {
    const cause = new Error('EBUSY');
    const error = new AssemblyError('write_failed', 'render/final-demo.mp4 could not be written', { cause });
    expect(error).toBeInstanceOf(Error);
    expect(error.name).toBe('AssemblyError');
    expect(error.code).toBe('write_failed');
    expect(error.message).toBe('render/final-demo.mp4 could not be written');
    expect(error.cause).toBe(cause);
  });

  it('nodeRenderFs.rm removes a folder with files and accepts a missing path', async () => {
    const work = path.join(temp.path, 'render', '.work');
    await nodeRenderFs.mkdir(path.join(work, 'inner'));
    await nodeRenderFs.writeFile(path.join(work, 'graph.txt'), 'a');
    await nodeRenderFs.append(path.join(work, 'graph.txt'), new Uint8Array([98]));
    await nodeRenderFs.writeFile(path.join(work, 'inner', 'mix.f32'), new Uint8Array([0, 1]));
    expect(fs.readFileSync(path.join(work, 'graph.txt'), 'utf8')).toBe('ab');

    await nodeRenderFs.rm(work);
    expect(fs.readdirSync(path.join(temp.path, 'render'))).toEqual([]);
    await expect(nodeRenderFs.rm(work)).resolves.toBeUndefined();
  });

  it('a RenderFs is what writeFileAtomic takes (tasks.md correction 2)', () => {
    expectTypeOf<RenderFs>().toExtend<FsOps>();
  });
});
