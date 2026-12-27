// One render, from the assembly file to the renamed video (specs/krate-demo-phase15/plan.md section 3.7; FR-012, FR-013,
// FR-019, FR-054). It reads the assembly and the files it names, nothing else.

import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { renameWithRetry } from '../project/manifest.ts';
import { prepareAudio } from './audio.ts';
import { checkVideo } from './check.ts';
import { WORK_DIR } from './constants.ts';
import type { RenderContext, RenderDeps } from './deps.ts';
import { AssemblyError } from './errors.ts';
import { filterGraph, recordingFiles, renderArguments } from './graph.ts';
import type { Assembly, RenderJob, RenderResult } from './index.ts';
import { requireAssembly } from './schemas.ts';
import { assText, chaptersText } from './text.ts';
import { changeFiles, ffmpeg, fromWorkFolder, messageOf, requireInputs } from './work-folder.ts';

/** The last argument of `renderArguments`. */
const VIDEO = 'video.mp4';

async function loadAssembly(projectDir: string, assemblyPath: string): Promise<Assembly> {
  let text: string;
  try {
    text = await fsp.readFile(path.join(projectDir, assemblyPath), 'utf8');
  } catch (error) {
    throw new AssemblyError('assembly_invalid', `${assemblyPath} cannot be read: ${messageOf(error)}`, { cause: error });
  }
  const assembly = requireAssembly(text);
  const { audio, files } = assembly;
  const listed = new Set(files.map((file) => file.path));
  const used = [...recordingFiles(assembly), ...audio.plugin.map((part) => part.file), audio.voice.file];
  const unlisted = used.find((file) => !listed.has(file));
  if (unlisted !== undefined) {
    throw new AssemblyError('assembly_invalid', `${assemblyPath} uses ${unlisted}, which is not in its list of files`);
  }
  return assembly;
}

async function renderPicture(assembly: Assembly, ctx: RenderContext): Promise<void> {
  const texts = { 'graph.txt': filterGraph(assembly), 'text.ass': assText(assembly), 'chapters.txt': chaptersText(assembly.chapters) };
  for (const [name, text] of Object.entries(texts)) {
    await changeFiles(`${WORK_DIR}/${name} could not be written`, ctx.fs.writeFile(path.join(ctx.work, name), text));
  }

  const { totalFrames } = assembly;
  let done = 0;
  const progress = (frame: number): void => {
    const next = Math.min(frame, totalFrames);
    if (next <= done) return;
    done = next;
    ctx.onProgress(done, totalFrames);
  };
  const inputs = recordingFiles(assembly).map((file) => fromWorkFolder(ctx, file));
  await ffmpeg('the render', { args: renderArguments(assembly, inputs), onFrame: progress }, ctx);
  progress(totalFrames);
}

async function renderInWorkFolder(job: RenderJob, ctx: RenderContext): Promise<RenderResult> {
  const { projectDir, work } = ctx;
  // Only the holder of the project's lock renders, so a folder that exists is a dead process's.
  await changeFiles(`${WORK_DIR} of an earlier render could not be removed`, ctx.fs.rm(work));
  const assembly = await loadAssembly(projectDir, job.assemblyPath);
  await requireInputs(projectDir, assembly.files);
  await changeFiles(`${WORK_DIR} could not be made`, ctx.fs.mkdir(work));

  const version = await ffmpeg('the version call of FFmpeg', { args: ['-version'] }, ctx);
  const { loudnessLufs, truePeakDbtp, gainsDb, limiterDbtp, encodes, warnings } = await prepareAudio(assembly, ctx);
  await renderPicture(assembly, ctx);
  await checkVideo(VIDEO, assembly, ctx);

  await requireInputs(projectDir, assembly.files);
  if (ctx.signal.aborted) throw new AssemblyError('stopped', 'the render was stopped');
  await changeFiles(`${job.outputPath} could not be replaced`,
    renameWithRetry(ctx.fs, path.join(work, VIDEO), path.join(projectDir, job.outputPath)));
  return {
    loudnessLufs, truePeakDbtp, gainsDb, limiterDbtp, encodes, warnings,
    durationMs: (assembly.totalFrames * 1000) / assembly.format.frameRate,
    frames: assembly.totalFrames,
    ffmpegVersion: version.split(/\r?\n/, 1)[0] ?? '',
  };
}

export async function renderAssembly(job: RenderJob, deps: RenderDeps): Promise<RenderResult> {
  const { projectDir, tools, env, signal, onProgress } = job;
  const work = path.resolve(projectDir, WORK_DIR);
  let result: RenderResult;
  try {
    result = await renderInWorkFolder(job, { ...deps, projectDir, tools, env, signal, onProgress, work });
  } catch (error) {
    await deps.fs.rm(work).catch(() => undefined); // the render's own error counts; the next one removes the folder
    throw error;
  }
  try {
    await deps.fs.rm(work);
  } catch (error) {
    // The video is in place, so this is no failed render.
    return { ...result, warnings: [...result.warnings, `${WORK_DIR} could not be removed: ${messageOf(error)}`] };
  }
  return result;
}
