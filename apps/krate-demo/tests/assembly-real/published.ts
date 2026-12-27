// The published videos of the real-FFmpeg cases (specs/krate-demo-phase22/tasks.md T076; plan section 7.2, rows 023 to
// 026): a synthetic project of project.ts, exported with a shipped preset through `createVideoCompositor` and the
// installed FFmpeg. No command. A project is made once per test file, whatever number of presets it is published with.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { runTool } from '../../src/assembly/ffmpeg.ts';
import type { RunTool } from '../../src/assembly/ffmpeg.ts';
import type { Assembly, AssemblyInput, RenderResult, ThumbnailPlan } from '../../src/assembly/index.ts';
import { DEFAULT_PUBLISHING_DIR, publishedSettings, readPreset } from '../../src/assembly/publishing.ts';
import { assemblyText } from '../../src/assembly/schemas.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { useProject } from './project.ts';
import type { Project, ProjectSpec, SharedProject } from './project.ts';
import { probeVideo } from './tones.ts';
import type { Probed } from './tones.ts';

export interface PublishOptions {
  /** The folder below `publish/`, and what a result is kept under. Default: the preset's ID. */
  readonly name?: string;
  /** Changes the input, which has the preset's values already, before the assembly and the thumbnail are planned. */
  readonly changeInput?: (input: AssemblyInput) => AssemblyInput;
  /** Makes every call of FFmpeg and ffprobe of the two renders. Default: the application's own `runTool`. */
  readonly run?: RunTool;
}
export interface Published {
  readonly assembly: Assembly;
  /** Of the thumbnail. */
  readonly plan: ThumbnailPlan;
  /** The absolute paths of the finished files. */
  readonly video: string;
  readonly thumbnail: string;
  /** ffprobe's answer about the video, with every frame counted. */
  readonly probe: Probed;
  /** What the application says about the video, with the gains it used. */
  readonly result: RenderResult;
}

interface PublishingProject {
  readonly shared: SharedProject;
  readonly published: Map<string, Promise<Published>>;
}
const projects = new Map<ProjectSpec, PublishingProject>();

/**
 * `useProject` for a spec that `publishProject` gets. Call it at the top of the test file: Vitest does not run an
 * `afterAll` that is registered inside a case, so the folder would stay. `render` of the result makes the default export
 * of the same recordings.
 */
export function usePublishingProject(spec: ProjectSpec): SharedProject {
  const shared = useProject(spec);
  projects.set(spec, { shared, published: new Map() });
  return shared;
}

async function publish({ dir, tools, input }: Project, presetId: string, name: string,
  { changeInput, run = runTool }: PublishOptions): Promise<Published> {
  const read = readPreset(DEFAULT_PUBLISHING_DIR, presetId);
  if (!read.ok) throw new Error(`${read.file} ${read.pointer}: ${read.message}`);
  const { preset } = read;
  const wanted: AssemblyInput = { ...input, settings: publishedSettings(input.settings, preset),
    publishing: { audioBitRate: preset.audioBitRate } };
  const published = changeInput?.(wanted) ?? wanted;

  const compositor = createVideoCompositor({ run });
  const assembly = compositor.build(published);
  const plan = compositor.planThumbnail(published);

  const assemblyPath = expectedPath('published-assembly', name);
  const thumbnailPath = expectedPath('published-thumbnail', name);
  const videoPath = expectedPath('published-video', name);
  fs.mkdirSync(path.join(dir, path.dirname(assemblyPath)), { recursive: true });
  fs.writeFileSync(path.join(dir, assemblyPath), assemblyText(assembly));

  const job = { projectDir: dir, tools, env: { ...process.env }, signal: new AbortController().signal };
  // One after the other: both work in the project's one work folder.
  await compositor.renderThumbnail({ ...job, plan, outputPath: thumbnailPath });
  const result = await compositor.render({ ...job, assemblyPath, outputPath: videoPath, onProgress: () => undefined });

  const video = path.join(dir, videoPath);
  return { assembly, plan, video, thumbnail: path.join(dir, thumbnailPath), probe: await probeVideo(tools, video), result };
}

/**
 * The project of `spec`, published with a shipped preset. The options belong to the name: the same name gives the first
 * result again. Never two at once, since they share the work folder.
 */
export function publishProject(spec: ProjectSpec, presetId: string, options: PublishOptions = {}): Promise<Published> {
  const project = projects.get(spec);
  if (project === undefined) {
    return Promise.reject(new Error('call usePublishingProject(spec) at the top of the test file first'));
  }
  const { shared, published } = project;
  const { name = presetId } = options;
  const made = published.get(name) ?? shared.project().then((p) => publish(p, presetId, name, options));
  published.set(name, made);
  return made;
}
