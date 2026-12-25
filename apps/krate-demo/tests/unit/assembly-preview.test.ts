// `krate-demo preview` (specs/krate-demo-phase15/tasks.md T051; plan section 2.1, last paragraph; spec FR-005, FR-014 to
// FR-018, SC-007 with R1): a real project and the real importer over the fake FFmpeg. What it shares with `export` is in
// assembly-inputs.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { buildAssembly } from '../../src/assembly/build.ts';
import type { Assembly, Piece, Placement } from '../../src/assembly/index.ts';
import { readAssembly } from '../../src/assembly/schemas.ts';
import { readWav } from '../../src/capture/wav.ts';
import type { WavData } from '../../src/capture/wav.ts';
import { assemblyInputOf, withAssemblyProject } from '../../src/cli/assembly-inputs.ts';
import type { AssemblyCommandDeps } from '../../src/cli/assembly-inputs.ts';
import { previewCommand } from '../../src/cli/preview.ts';
import { runCli } from '../../src/cli/run.ts';
import type { ExitCode } from '../../src/cli/run.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-preview-');

const VIDEO = 'render/preview.mp4';
const ASSEMBLY = 'render/preview-assembly.json';
const TRACK = 'render/preview-narration.wav';
const EXPORT_TRACK = 'media/narration.wav';

const file = (project: AssemblyTestProject, relative: string): string => path.join(project.dir, ...relative.split('/'));
const hashOf = (absolute: string): string => sha256Hex(fs.readFileSync(absolute));

interface Outcome { readonly code: ExitCode; readonly out: readonly string[]; readonly err: string }

/** `out` holds the lines of stdout. */
async function preview(project: AssemblyTestProject, fake: FakeFfmpeg = fakeFfmpeg(),
  more: AssemblyCommandDeps = {}): Promise<Outcome> {
  const io = project.io();
  const code = await previewCommand([project.dir], io, project.deps(fake, more));
  return { code, out: io.out().split('\n').slice(0, -1), err: io.err() };
}

async function statusText(project: AssemblyTestProject): Promise<string> {
  const io = project.io();
  expect(await runCli(['status', project.dir], io)).toBe(0);
  return io.out();
}

function previewAssembly(project: AssemblyTestProject): Assembly {
  const read = readAssembly(fs.readFileSync(file(project, ASSEMBLY), 'utf8'));
  if (read.kind !== 'readable') throw new Error(`the preview's assembly is ${read.kind}`);
  return read.assembly;
}

async function previewTrack(project: AssemblyTestProject): Promise<WavData> {
  const read = await readWav(file(project, TRACK));
  if (!read.ok) throw new Error(read.reason);
  return read.wav;
}

/** The export's assembly of the project as it is now, with its track written outside the project. */
async function exportAssembly(project: AssemblyTestProject): Promise<Assembly> {
  const built: Assembly[] = [];
  const io = project.io();
  await withAssemblyProject('export', [project.dir], io, {}, async (ready) => {
    const track = path.join(temp.path, 'export-track.wav');
    const fit = await ready.importer.fit(ready.inputs);
    await ready.importer.writeTrackTo(ready.inputs, fit, track);
    built.push(buildAssembly(assemblyInputOf(ready, 'export', fit, { path: EXPORT_TRACK, sha256: hashOf(track) })));
    return 0;
  });
  const [assembly] = built;
  if (assembly === undefined) throw new Error(`no assembly: ${io.err()}`);
  return assembly;
}

const refusalsOf = async (project: AssemblyTestProject): Promise<readonly string[]> =>
  (await createNarrationImporter().readiness(await project.open())).exportRefusals;

/** The lines after those about the video, of which the last one names FFmpeg. */
function afterTheVideo(out: readonly string[]): readonly string[] {
  const first = out.indexOf(`video: ${VIDEO}`);
  const last = out.findIndex((line) => line.startsWith('FFmpeg: '));
  expect(first).toBeGreaterThan(-1);
  expect(last).toBeGreaterThan(first);
  return out.slice(last + 1);
}

describe('SC-007: a preview changes nothing', () => {
  it('only its three files are new, and status prints the same text', async () => {
    const project = await buildAssemblyProject(temp.path);
    await project.recordAssembled(); // so that the four artifacts of an export are there too
    const before = project.snapshotOfFiles('contents');
    const status = await statusText(project);
    const fake = fakeFfmpeg();

    const { code, out, err } = await preview(project, fake);
    expect({ code, err }).toEqual({ code: 0, err: '' });
    expect(fake.callsOf('render')).toHaveLength(1);
    expect(out[0]).toMatch(/^rendering \d+ %$/);
    expect(afterTheVideo(out)).toEqual([]);

    const own = [ASSEMBLY, TRACK, VIDEO];
    const after = project.snapshotOfFiles('contents');
    expect(after.filter((e) => !own.includes(e.path))).toEqual(before);
    expect(after.flatMap((e) => (own.includes(e.path) ? [e.path] : []))).toEqual(own);
    expect(await statusText(project)).toBe(status);
  });

  it('a second one renders again, from the same assembly', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }] });
    const fake = fakeFfmpeg();
    expect((await preview(project, fake)).code).toBe(0);
    const first = hashOf(file(project, ASSEMBLY));
    expect((await preview(project, fake)).code).toBe(0);
    expect(fake.callsOf('render')).toHaveLength(2);
    expect(hashOf(file(project, ASSEMBLY))).toBe(first);
  });
});

describe('FR-014, SC-007: against the export of the same project', () => {
  it('the assembly differs only in the format, the frames, the placement, the text sizes and the track', async () => {
    const project = await buildAssemblyProject(temp.path);
    const exported = await exportAssembly(project);
    expect((await preview(project)).code).toBe(0);
    const made = previewAssembly(project);

    expect(Object.keys(made).sort()).toEqual(Object.keys(exported).sort());
    for (const member of ['schemaVersion', 'background', 'font', 'cues', 'chapters', 'settings'] as const) {
      expect(made[member], member).toEqual(exported[member]);
    }
    expect(made.audio).toEqual({ ...exported.audio, voice: { ...exported.audio.voice, file: TRACK } });
    // The same files with the same bytes, the track's included.
    const hashes = ({ files }: Assembly): Readonly<Record<string, string>> =>
      Object.fromEntries(files.map((f) => [f.path === EXPORT_TRACK ? TRACK : f.path, f.sha256]));
    expect(hashes(made)).toEqual(hashes(exported));
    expect(made.files.map((f) => f.path)).not.toContain(EXPORT_TRACK);
    expect(hashes(made)[TRACK]).toBe(hashOf(file(project, TRACK)));

    expect(exported.format).toMatchObject({ width: 1920, height: 1080, frameRate: 60 });
    expect(made.format).toEqual({
      ...exported.format, width: 960, height: 540, frameRate: 30, videoCodec: 'h264', videoPreset: 'veryfast',
    });

    // Each of the two frames is the nearest one to the same time.
    const sameTime = (frame: number, exportedFrame: number): void => {
      expect(Math.abs(frame / 30 - exportedFrame / 60)).toBeLessThanOrEqual(0.5 / 30 + 0.5 / 60 + 1e-9);
    };
    expect([made.totalFrames, exported.totalFrames]).toEqual([427, 855]); // 3000 + 7247 + 4000 ms

    // What is shown of a recording is counted in the recording's own frames, so it is the same.
    const withoutPlace = (piece: Piece): object => ({ ...piece, fromFrame: null, frames: null, placement: null });
    expect(made.pieces.map(withoutPlace)).toEqual(exported.pieces.map(withoutPlace));
    for (const [i, { fromFrame, frames }] of made.pieces.entries()) {
      const other = exported.pieces[i];
      if (other === undefined) throw new Error('unreachable: the lengths are equal');
      sameTime(fromFrame, other.fromFrame);
      sameTime(fromFrame + frames, other.fromFrame + other.frames);
    }

    expect(made.texts).toHaveLength(exported.texts.length);
    for (const [i, text] of made.texts.entries()) {
      const other = exported.texts[i];
      if (other === undefined) throw new Error('unreachable: the lengths are equal');
      const { fromFrame, toFrame } = text;
      expect(text).toEqual({ ...other, x: other.x / 2, y: other.y / 2, size: other.size / 2, fromFrame, toFrame });
      sameTime(fromFrame, other.fromFrame);
      sameTime(toFrame, other.toFrame);
    }
  });

  it('a picture has half the size and place, or those of R1 when it would be higher than 448 px', async () => {
    const project = await buildAssemblyProject(temp.path);
    const exported = await exportAssembly(project);
    expect((await preview(project)).code).toBe(0);
    const placements = ({ pieces }: Assembly): Readonly<Record<string, Placement>> => Object.fromEntries(
      pieces.flatMap((p) => (p.kind === 'card' ? [] : [[p.file.split('/')[2] ?? '', p.placement] as const])));

    const full = { x: 240, y: 90, width: 1440, height: 900 };
    expect(placements(exported)).toEqual({ first: full, second: { x: 320, y: 180, width: 1280, height: 720 }, third: full });
    const reduced = { x: 122, y: 46, width: 716, height: 448 };
    expect(placements(previewAssembly(project)))
      .toEqual({ first: reduced, second: { x: 160, y: 90, width: 640, height: 360 }, third: reduced });
  });
});

describe('what an export refuses', () => {
  it('FR-016: a segment 5000 ms short of its narration is held for 150 frames', async () => {
    const project = await buildAssemblyProject(temp.path,
      { segments: [{ id: 'one', contentMs: 2000, voice: { durationMs: 7000 } }] });
    const { code, out } = await preview(project);
    expect(code).toBe(0);
    // The opening title's 3000 ms and the content's 2000 come before the freeze.
    expect(previewAssembly(project).pieces.filter((p) => p.kind === 'held')).toMatchObject([{ fromFrame: 150, frames: 150 }]);
    expect(afterTheVideo(out)).toEqual([expect.stringMatching(/^segment one: .*needs 5000 ms more/)]);
  });

  it('FR-005, FR-015: a missing, a stale and an unusable voice give subtitles over the estimate, without speech', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [
      { id: 'gone', voice: { state: 'missing' } },
      { id: 'old', voice: { state: 'stale' }, estimatedDurationMs: 2500 },
      { id: 'broken', voice: { state: 'unusable' } },
      { id: 'good' },
    ] });
    const refusals = await refusalsOf(project);
    expect(refusals.map((line) => line.split(':')[0])).toEqual(['segment gone', 'segment old', 'segment broken']);

    const { code, out, err } = await preview(project);
    expect({ code, err }).toEqual({ code: 0, err: '' });
    expect(afterTheVideo(out)).toEqual(refusals);

    const { cues, audio } = previewAssembly(project);
    // Segments of 5000 ms, after the opening title's 3000.
    expect(cues.map((c) => [c.narrationSegmentId, c.startMs, c.endMs])).toEqual([
      ['gone_voice', 3000, 6000], ['old_voice', 8000, 10_500], ['broken_voice', 13_000, 16_000], ['good_voice', 18_000, 22_000],
    ]);
    // The first change of the plugin's level is the ramp of 200 ms before the only voice.
    expect(audio.gainCurve[0]).toEqual({ atSample: 17_800 * 48, db: 0 });
    expect(audio.gainCurve[1]).toEqual({ atSample: 18_000 * 48, db: -12 });

    const { samples } = await previewTrack(project);
    const at = (ms: number): number => ms * 48 * 2;
    expect(samples).toHaveLength(at(20_000));
    expect(samples.subarray(0, at(15_000)).every((x) => x === 0)).toBe(true);
    expect(samples.subarray(at(15_000), at(19_000)).some((x) => x !== 0)).toBe(true);
  });

  it('without any voice the track is written and silent', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [
      { id: 'one', voice: { state: 'missing' } }, { id: 'two', voice: { state: 'missing' } },
    ] });
    const { code, out } = await preview(project, fakeFfmpeg({ levels: { 'voice measurement': [{ lufs: null }] } }));
    expect(code).toBe(0);
    expect(out).toContainEqual(expect.stringMatching(/^gains: voice silent, plugin /));
    expect(afterTheVideo(out)).toEqual(await refusalsOf(project));

    const { samples, frames } = await previewTrack(project);
    expect(frames).toBe(10_000 * 48);
    expect(samples.every((x) => x === 0)).toBe(true);
    const { cues, audio } = previewAssembly(project);
    expect(cues.map((c) => c.narrationSegmentId)).toEqual(['one_voice', 'two_voice']);
    expect(audio.gainCurve).toEqual([]);
  });

  it('a removed segment that is still recorded is named after the other refusals', async () => {
    const project = await buildAssemblyProject(temp.path,
      { segments: [{ id: 'one', voice: { state: 'missing' } }, { id: 'two' }] });
    await project.editDemo((demo) => ({ ...demo, segments: demo.segments.slice(0, 1), narration: demo.narration.slice(0, 1),
      targetDurationMs: 5000 }));
    const { code, out } = await preview(project);
    expect(code).toBe(0);
    expect(afterTheVideo(out)).toEqual([
      ...await refusalsOf(project), expect.stringMatching(/^segment two: removed from demo\.json .*krate-demo run /),
    ]);
  });
});

describe('FR-005: a segment without a recording', () => {
  it('exit 1, the segment named, nothing written', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }, { id: 'two', recording: false }] });
    const before = project.snapshotOfFiles('contents');
    const fake = fakeFfmpeg();
    const { code, out, err } = await preview(project, fake);
    expect({ code, out }).toEqual({ code: 1, out: [] });
    expect(err).toMatch(/^segment two: .*not-recorded.*\n$/);
    expect(fake.calls).toEqual([]);
    expect(project.snapshotOfFiles('contents')).toEqual(before);
  });

  it('the importer decides it, not the recordings alone', async () => {
    const project = await buildAssemblyProject(temp.path, { segments: [{ id: 'one' }, { id: 'two' }] });
    const before = project.snapshotOfFiles('contents');
    const importer = createNarrationImporter();
    const { code, out, err } = await preview(project, fakeFfmpeg(), { createNarration: () => ({
      ...importer,
      readiness: async (p) => ({ ...await importer.readiness(p), previewAllowed: false, missingRecordings: ['two'] }),
    }) });
    expect({ code, out, err }).toEqual({ code: 1, out: [],
      err: `segment two: it has no current recording; run krate-demo run "${project.dir}" --host <exe> --segment two\n` });
    expect(project.snapshotOfFiles('contents')).toEqual(before);
  });
});
