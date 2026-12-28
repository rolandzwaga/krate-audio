// `krate-demo status` and the published files (specs/krate-demo-phase22/tasks.md T055; plan section 3.9, PD20; spec
// FR-048 and what SC-020 says of `status`). The assembly is the compositor's own; the video and the thumbnail are
// stand-ins, because nothing is rendered here.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { createVideoCompositor } from '../../src/assembly/compositor.ts';
import { effectiveSettings, readRenderConfiguration } from '../../src/assembly/configuration.ts';
import { srtText } from '../../src/assembly/cues.ts';
import { DEFAULT_PUBLISHING_DIR, publishedSettings, readPreset } from '../../src/assembly/publishing.ts';
import type { PublishingPreset } from '../../src/assembly/publishing.ts';
import { assemblyText } from '../../src/assembly/schemas.ts';
import { recordingProblems } from '../../src/cli/assembly-inputs.ts';
import { loadNarrationProject } from '../../src/cli/narration-inputs.ts';
import { runCli } from '../../src/cli/run.ts';
import { statusCommand } from '../../src/cli/status.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p22-status-');

const KINDS = ['published-assembly', 'published-subtitles', 'published-thumbnail', 'published-video'] as const;
type PublishedKind = (typeof KINDS)[number];

const WIDE: PublishingPreset = {
  schemaVersion: 1,
  id: 'example-wide',
  destination: 'Example wide',
  output: { size: { width: 1920, height: 1080 }, frameRate: 60, codec: 'h264' },
  aspectRatio: '16:9',
  audioBitRate: 384_000,
  targetLufs: -14,
  truePeakDbtp: -1,
  maxDurationMs: 90_000,
  source: { urls: ['https://example.com/limits'], readOn: '2026-12-26' },
};
const SQUARE: PublishingPreset = {
  ...WIDE, id: 'example-square', destination: 'Example square',
  output: { size: { width: 1080, height: 1080 }, frameRate: 30, codec: 'h264' }, aspectRatio: '1:1', audioBitRate: 256_000,
};

const publishingDir = (): string => path.join(temp.path, 'publishing');

/** Text is written as given. */
function writePreset(id: string, content: PublishingPreset | string): void {
  fs.mkdirSync(publishingDir(), { recursive: true });
  fs.writeFileSync(path.join(publishingDir(), `${id}.json`), typeof content === 'string' ? content : JSON.stringify(content));
}

const fileOf = (project: AssemblyTestProject, kind: PublishedKind, id = WIDE.id): string =>
  path.join(project.dir, ...expectedPath(kind, id).split('/'));

/** What an export with the preset leaves behind: the narration track up to date, and the four files recorded. */
async function publish(project: AssemblyTestProject, id: string, dir = publishingDir()): Promise<void> {
  const inputs = await loadNarrationProject(project.dir, project.env);
  const { pm, demo, projectDir } = inputs;
  const importer = createNarrationImporter();
  const fit = await importer.fit(inputs);
  const trackLine = inputs.status.lines.find((line) => line.kind === 'narration-track');
  if (trackLine?.state !== 'current') await importer.buildNarrationTrack(inputs, fit);
  const track = pm.entries().find((entry) => entry.kind === 'narration-track');
  if (track === undefined) throw new Error('the narration track is not recorded');

  const read = readPreset(dir, id);
  if (!read.ok) throw new Error(`${read.file} at ${read.pointer}: ${read.message}`);
  const file = await readRenderConfiguration(projectDir);
  if (!file.ok) throw new Error(file.message);
  const { lines, recordings } = recordingProblems(projectDir, demo, inputs.status);
  expect(lines).toEqual([]);

  const assembly = createVideoCompositor().build({
    profile: 'export', demo, fit, recordings,
    settings: publishedSettings(effectiveSettings(file.configuration, readSnapshot(project.paths.snapshot).plugin), read.preset),
    narrationTrack: { path: track.path, sha256: track.sha256 },
    publishing: { audioBitRate: read.preset.audioBitRate },
  });
  const contents: Readonly<Record<PublishedKind, string>> = {
    'published-assembly': assemblyText(assembly),
    'published-subtitles': srtText(assembly.cues),
    'published-thumbnail': 'not a real thumbnail\n',
    'published-video': 'not a real video\n',
  };
  for (const kind of KINDS) {
    fs.mkdirSync(path.dirname(fileOf(project, kind, id)), { recursive: true });
    fs.writeFileSync(fileOf(project, kind, id), contents[kind]);
  }
  for (const kind of KINDS) await pm.record({ kind, key: id, path: expectedPath(kind, id) });
}

/** A project with one segment that was exported with each of these presets. */
async function published(...presets: readonly PublishingPreset[]): Promise<AssemblyTestProject> {
  const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }] });
  for (const preset of presets) {
    writePreset(preset.id, preset);
    await publish(project, preset.id);
  }
  return project;
}

/** The lines of `status` with the presets of the temporary folder, or with those of the application. It writes nothing. */
async function statusLines(project: AssemblyTestProject,
  presets: 'temporary' | 'shipped' = 'temporary'): Promise<readonly string[]> {
  const before = project.snapshotOfFiles('full');
  const io = project.io();
  if (presets === 'shipped') expect(await runCli(['status', project.dir], io)).toBe(0);
  else await statusCommand({ projectDir: project.dir }, io, { publishingDir: publishingDir() });
  expect(io.err()).toBe('');
  expect(project.snapshotOfFiles('full'), 'status writes nothing').toEqual(before);
  expect(io.out().endsWith('\n')).toBe(true);
  return io.out().slice(0, -1).split('\n');
}

const publishedLines = (lines: readonly string[]): readonly string[] => lines.filter((line) => /^\S+ published-/.test(line));

/** The four lines of a preset: `state` for all of them, but for the kinds that `states` names. */
function linesOf(id: string, state: string, states: Partial<Record<PublishedKind, string>> = {}): readonly string[] {
  return KINDS.map((kind) => {
    const [word = '', ...reason] = (states[kind] ?? state).split(' ');
    return [word, `${kind}:${id}`, expectedPath(kind, id), ...reason].join(' ');
  });
}

const settingChanged = (names: string): string => `stale (setting changed: ${names})`;

describe('the published files in status (FR-048, SC-020)', () => {
  it('all four are current, and a preset that was never exported has no line', async () => {
    const project = await published(WIDE);
    writePreset(SQUARE.id, SQUARE);
    const lines = await statusLines(project);
    expect(publishedLines(lines)).toEqual(linesOf(WIDE.id, 'current'));
    expect(lines.join('\n')).not.toContain(SQUARE.id);
    expect(lines.at(-1)).toMatch(/, modified 0, missing 0, stale 0, not-recorded 0$/);
  });

  it.each<[string, Partial<PublishingPreset>, string]>([
    ['size', { output: { ...WIDE.output, size: { width: 1280, height: 720 } } }, 'output'],
    ['loudness', { targetLufs: -16 }, 'targetLufs'],
    ['audio bit rate', { audioBitRate: 128_000 }, 'audioBitRate'],
  ])('another %s in the preset makes all four stale and is named', async (_what, change, setting) => {
    const project = await published(WIDE);
    writePreset(WIDE.id, { ...WIDE, ...change });
    const lines = await statusLines(project);
    expect(publishedLines(lines)).toEqual(linesOf(WIDE.id, settingChanged(setting)));
    expect(lines.at(-1)).toMatch(/, modified 0, missing 0, stale 4, not-recorded 0$/);
  });

  it('a setting of the project makes them stale, unless the preset sets it', async () => {
    const project = await published(WIDE);
    project.writeSettings({ schemaVersion: 1, targetLufs: -20, output: { codec: 'hevc' } });
    expect(publishedLines(await statusLines(project))).toEqual(linesOf(WIDE.id, 'current'));
    project.writeSettings({ schemaVersion: 1, targetLufs: -20, drawSubtitles: false });
    expect(publishedLines(await statusLines(project))).toEqual(linesOf(WIDE.id, settingChanged('drawSubtitles')));
  });

  it('another title makes all four stale', async () => {
    const project = await published(WIDE);
    await project.editDemo((demo) => ({ ...demo, title: 'Another title' }));
    expect(publishedLines(await statusLines(project))).toEqual(linesOf(WIDE.id, 'stale (part titles changed)'));
  });

  it('a new recording makes all four stale', async () => {
    const project = await published(WIDE);
    await project.replaceRecording('one', 'video', 'recorded');
    expect(publishedLines(await statusLines(project))).toEqual(linesOf(WIDE.id, 'stale (set execution-log changed)'));
  });

  it('a changed input and a changed setting are both named, the input first', async () => {
    const project = await published(WIDE);
    await project.editDemo((demo) => ({ ...demo, title: 'Another title' }));
    writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    expect(publishedLines(await statusLines(project)))
      .toEqual(linesOf(WIDE.id, 'stale (part titles changed; setting changed: targetLufs)'));
  });

  it.each<[string, PublishedKind, 'modified' | 'missing']>([
    ['an edited thumbnail', 'published-thumbnail', 'modified'],
    ['an edited SRT', 'published-subtitles', 'modified'],
    ['an edited video', 'published-video', 'modified'],
    ['a deleted thumbnail', 'published-thumbnail', 'missing'],
  ])('%s: %s is %s, also when a setting changed at the same time (PD20)', async (_what, kind, state) => {
    const project = await published(WIDE);
    if (state === 'missing') fs.rmSync(fileOf(project, kind));
    else fs.appendFileSync(fileOf(project, kind), 'edited\n');
    expect(publishedLines(await statusLines(project))).toEqual(linesOf(WIDE.id, 'current', { [kind]: state }));

    writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    const lines = await statusLines(project);
    expect(publishedLines(lines)).toEqual(linesOf(WIDE.id, settingChanged('targetLufs'), { [kind]: state }));
    expect(lines.at(-1)).toContain(state === 'missing' ? ', modified 0, missing 1, stale 3,' : ', modified 1, missing 0, stale 3,');
  });

  it('a second preset with unchanged settings stays current', async () => {
    const project = await published(WIDE, SQUARE);
    writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    expect([...publishedLines(await statusLines(project))].sort())
      .toEqual([...linesOf(SQUARE.id, 'current'), ...linesOf(WIDE.id, settingChanged('targetLufs'))].sort());
  });
});

describe('a published assembly this build cannot read', () => {
  it('another version: it is modified, and the other three are stale and name both versions', async () => {
    const project = await published(WIDE);
    const file = fileOf(project, 'published-assembly');
    fs.writeFileSync(file, JSON.stringify({ ...(JSON.parse(fs.readFileSync(file, 'utf8')) as object), schemaVersion: 2 }));
    expect(publishedLines(await statusLines(project))).toEqual(linesOf(WIDE.id,
      'stale (the recorded assembly has schemaVersion 2, this build reads 1)', { 'published-assembly': 'modified' }));
  });

  it('text that is not JSON: the same, with the reason on one line', async () => {
    const project = await published(WIDE);
    fs.writeFileSync(fileOf(project, 'published-assembly'), '{ "schemaVersion": 1,\n  nonsense\n');
    const [assembly, ...others] = publishedLines(await statusLines(project));
    expect(assembly).toBe(linesOf(WIDE.id, 'modified')[0]);
    expect(others).toHaveLength(3);
    for (const line of others) expect(line).toMatch(/^stale .+ \(the recorded assembly cannot be read: not JSON: .+\)$/);
  });

  it('a missing one has no settings to compare', async () => {
    const project = await published(WIDE);
    fs.rmSync(fileOf(project, 'published-assembly'));
    writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    expect(publishedLines(await statusLines(project)))
      .toEqual(linesOf(WIDE.id, 'current', { 'published-assembly': 'missing' }));
  });
});

describe('settings that cannot be compared', () => {
  const NOT_CHECKED = `the settings of publish/${WIDE.id}/ were not checked: `;

  it.each<[string, () => void, RegExp]>([
    ['an unknown bit rate', () => { writePreset(WIDE.id, JSON.stringify({ ...WIDE, audioBitRate: 1 })); },
      /^publishing\/example-wide\.json at \/audioBitRate: must be one of \[128000,256000,384000\]$/],
    ['text that is not JSON', () => { writePreset(WIDE.id, '{\n  nonsense\n'); },
      /^publishing\/example-wide\.json: not UTF-8 JSON: ./],
    ['no file', () => { fs.rmSync(path.join(publishingDir(), `${WIDE.id}.json`)); },
      /^publishing\/example-wide\.json: does not exist$/],
  ])('%s: exactly one line more, before the summary, and every other line as before', async (_what, breakPreset, problem) => {
    const project = await published(WIDE);
    const before = await statusLines(project);
    breakPreset();
    const lines = await statusLines(project);
    const added = lines.at(-2) ?? '';
    expect(lines).toEqual([...before.slice(0, -1), added, before.at(-1)]);
    expect(added.startsWith(NOT_CHECKED), added).toBe(true);
    expect(added.slice(NOT_CHECKED.length)).toMatch(problem);
  });

  it('a broken preset does not stop the check of another', async () => {
    const project = await published(WIDE, SQUARE);
    writePreset(WIDE.id, '');
    writePreset(SQUARE.id, { ...SQUARE, targetLufs: -16 });
    const lines = await statusLines(project);
    expect([...publishedLines(lines)].sort())
      .toEqual([...linesOf(SQUARE.id, settingChanged('targetLufs')), ...linesOf(WIDE.id, 'current')].sort());
    expect(lines.filter((line) => line.startsWith(NOT_CHECKED))).toHaveLength(1);
  });

  it('a render configuration that cannot be read is said without a default export too', async () => {
    const project = await published(WIDE);
    project.writeSettings({ schemaVersion: 1, openingTitleMs: -1 });
    const lines = await statusLines(project);
    expect(publishedLines(lines)).toEqual(linesOf(WIDE.id, 'current'));
    expect(lines.at(-2)).toBe('assembly settings not checked: render-configuration.json at /openingTitleMs: must be >= 0');
  });
});

it('krate-demo status reads the presets of the application', async () => {
  const project = await published(WIDE);
  await publish(project, 'youtube', DEFAULT_PUBLISHING_DIR);
  const lines = await statusLines(project, 'shipped');
  expect([...publishedLines(lines)].sort()).toEqual([...linesOf(WIDE.id, 'current'), ...linesOf('youtube', 'current')].sort());
  expect(lines.filter((line) => line.includes('not checked')))
    .toEqual([`the settings of publish/${WIDE.id}/ were not checked: publishing/${WIDE.id}.json: does not exist`]);
});
