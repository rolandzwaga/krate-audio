// `krate-demo export --preset <id>` (specs/krate-demo-phase22/tasks.md T070; plan sections 2.1 and 3.9; SC-020, SC-021,
// SC-036; FR-043 to FR-049, FR-051, FR-053, FR-064), on a real project with the real narration importer, the fake FFmpeg
// and presets in the temporary folder.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { RenderFs } from '../../src/assembly/deps.ts';
import type { Assembly } from '../../src/assembly/index.ts';
import type { PublishingPreset } from '../../src/assembly/publishing.ts';
import { exportCommand } from '../../src/cli/export.ts';
import type { SignalSeam } from '../../src/cli/run-command.ts';
import type { ExitCode } from '../../src/cli/run.ts';
import { statusCommand } from '../../src/cli/status.ts';
import type { RunLock } from '../../src/engine/jobs.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { expectedPath } from '../../src/project/kinds.ts';
import type { ArtifactEntry } from '../../src/project/manifest.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyProjectOptions, AssemblyTestProject } from '../helpers/assembly-project.ts';
import { TEST_RUN_ID } from '../helpers/engine-run-context.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p22-export-');

const KINDS = ['published-assembly', 'published-subtitles', 'published-thumbnail', 'published-video'] as const;
type PublishedKind = (typeof KINDS)[number];

/** The finished video is 9000 ms long, 7000 ms of it the two cards. */
const ONE = { segments: [{ id: 'one', contentMs: 2000, voice: { durationMs: 1200 } }] } as const;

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
const UPRIGHT: PublishingPreset = {
  ...WIDE, id: 'example-upright', destination: 'Example upright',
  output: { size: { width: 1080, height: 1920 }, frameRate: 30, codec: 'h264' }, aspectRatio: '9:16',
  audioBitRate: 128_000, targetLufs: -16, truePeakDbtp: -2,
};

const publishingDir = (): string => path.join(temp.path, 'publishing');

/** Text is written as given. */
function writePreset(id: string, content: object | string): void {
  fs.mkdirSync(publishingDir(), { recursive: true });
  fs.writeFileSync(path.join(publishingDir(), `${id}.json`), typeof content === 'string' ? content : JSON.stringify(content));
}

const file = (project: AssemblyTestProject, relative: string): string => path.join(project.dir, ...relative.split('/'));
const hashOf = (project: AssemblyTestProject, relative: string): string =>
  sha256Hex(fs.readFileSync(file(project, relative)));
const pathOf = (kind: PublishedKind, id = WIDE.id): string => expectedPath(kind, id);
const textOf = (project: AssemblyTestProject, kind: PublishedKind, id = WIDE.id): string =>
  fs.readFileSync(file(project, pathOf(kind, id)), 'utf8');
const assemblyOf = (project: AssemblyTestProject, id = WIDE.id): Assembly =>
  JSON.parse(textOf(project, 'published-assembly', id)) as Assembly;

const LOCK = 'execution/run.lock';

/** The contents of the project at and below these paths, or everywhere else. */
function treeOf(project: AssemblyTestProject, paths: readonly string[], keep: 'only' | 'without' = 'only'): readonly unknown[] {
  const isBelow = (p: string): boolean => paths.some((b) => p === b || p.startsWith(`${b}/`));
  return project.snapshotOfFiles('contents').filter((entry) => isBelow(entry.path) === (keep === 'only'));
}

function testSignals(): SignalSeam & { readonly stop: () => void } {
  const handlers = new Set<() => void>();
  return {
    on: (_name, handler) => {
      handlers.add(handler);
    },
    off: (_name, handler) => {
      handlers.delete(handler);
    },
    stop: () => {
      for (const handler of [...handlers]) handler();
    },
  };
}

interface Outcome {
  readonly code: ExitCode; readonly out: string; readonly err: string; readonly fake: FakeFfmpeg;
  /** `call <kind>` and `<from> -> <to>`, in order. */
  readonly steps: readonly string[];
  /** The hashes that project.json had at the moves. */
  readonly manifests: ReadonlySet<string>;
}

interface ExportOptions {
  readonly fake?: FakeFfmpeg;
  /** Runs in place of each rename; `rename` makes it. */
  readonly onRename?: (from: string, to: string, rename: () => Promise<void>) => Promise<void>;
  readonly signals?: SignalSeam;
}

/** One export, with the preset of this ID or without one. However it ends, no work folder is left. */
async function exportOf(project: AssemblyTestProject, id: string | null, options: ExportOptions = {}): Promise<Outcome> {
  const { fake = fakeFfmpeg(), onRename, signals = testSignals() } = options;
  const steps: string[] = [];
  const manifests = new Set<string>();
  const relative = (p: string): string => path.relative(project.dir, p).replaceAll('\\', '/');
  const renderFs: RenderFs = {
    ...nodeRenderFs,
    rename: async (from, to) => {
      steps.push(`${relative(from)} -> ${relative(to)}`);
      manifests.add(hashOf(project, 'project.json'));
      const rename = (): Promise<void> => nodeRenderFs.rename(from, to);
      await (onRename === undefined ? rename() : onRename(relative(from), relative(to), rename));
    },
  };
  const logged: FakeFfmpeg = { ...fake, run: (job, clock) => {
    const before = fake.calls.length;
    const end = fake.run(job, clock);
    steps.push(`call ${fake.calls[before]?.kind ?? 'none'}`);
    return end;
  } };
  const io = project.io({ signals });
  const code = await exportCommand([project.dir, ...(id === null ? [] : ['--preset', id])], io,
    project.deps(logged, { fs: renderFs, publishingDir: publishingDir() }));
  for (const folder of ['render/.work', 'publish/.work']) expect(fs.existsSync(file(project, folder)), folder).toBe(false);
  return { code, out: io.out(), err: io.err(), fake, steps, manifests };
}

function expectRendered(outcome: Outcome): void {
  expect({ code: outcome.code, err: outcome.err }).toEqual({ code: 0, err: '' });
  expect([outcome.fake.callsOf('thumbnail').length, outcome.fake.callsOf('render').length]).toEqual([1, 1]);
}

function expectUpToDate(outcome: Outcome): void {
  expect({ code: outcome.code, out: outcome.out, err: outcome.err }).toEqual({ code: 0, out: 'up to date\n', err: '' });
  expect(outcome.steps).toEqual([]);
}

/** A project that was exported with each of these presets. */
async function published(presets: readonly PublishingPreset[] = [WIDE],
  options: AssemblyProjectOptions = ONE): Promise<AssemblyTestProject> {
  const project = await buildAssemblyProject(temp.path, options);
  for (const preset of presets) {
    writePreset(preset.id, preset);
    expectRendered(await exportOf(project, preset.id));
    expect(fs.existsSync(file(project, LOCK))).toBe(false);
  }
  return project;
}

async function statusLines(project: AssemblyTestProject): Promise<readonly string[]> {
  const io = project.io();
  await statusCommand({ projectDir: project.dir }, io, { publishingDir: publishingDir() });
  return io.out().trimEnd().split('\n');
}

/** The state of each published file in `status`, in the order of `KINDS`; undefined for one that is not listed. */
async function statesOf(project: AssemblyTestProject, id = WIDE.id): Promise<readonly (string | undefined)[]> {
  const words = (await statusLines(project)).map((line) => line.split(' '));
  return KINDS.map((kind) => words.find(([, name]) => name === `${kind}:${id}`)?.[0]);
}
const all = (state: string | undefined): readonly (string | undefined)[] => KINDS.map(() => state);

function entriesOf(project: AssemblyTestProject, id = WIDE.id): readonly ArtifactEntry[] {
  const { artifacts } = JSON.parse(fs.readFileSync(file(project, 'project.json'), 'utf8')) as
    { readonly artifacts: readonly ArtifactEntry[] };
  return artifacts.filter((entry) => entry.kind.startsWith('published-') && entry.key === id);
}

describe('one preset, one folder (FR-043, FR-047, FR-049)', () => {
  it('two presets write only their own folder, and a second call starts no tool', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const CHANGES = ['publish', 'project.json', 'media/narration.wav'];
    const rest = treeOf(project, CHANGES, 'without');
    writePreset(WIDE.id, WIDE);
    writePreset(UPRIGHT.id, UPRIGHT);

    expectRendered(await exportOf(project, WIDE.id));
    expect(treeOf(project, CHANGES, 'without')).toEqual(rest);
    expect(await statesOf(project)).toEqual(all('current'));
    expect(await statesOf(project, UPRIGHT.id), 'never exported, so not listed').toEqual(all(undefined));
    const first = treeOf(project, [`publish/${WIDE.id}`, 'media/narration.wav']);

    expectRendered(await exportOf(project, UPRIGHT.id));
    expect(treeOf(project, CHANGES, 'without')).toEqual(rest);
    expect(treeOf(project, [`publish/${WIDE.id}`, 'media/narration.wav'])).toEqual(first);
    expect(fs.readdirSync(file(project, 'publish')).sort()).toEqual([UPRIGHT.id, WIDE.id]);

    for (const { id } of [WIDE, UPRIGHT]) {
      expect(fs.readdirSync(file(project, `publish/${id}`)).sort())
        .toEqual(['assembly.json', 'subtitles.srt', 'thumbnail.jpg', 'video.mp4']);
      expect(await statesOf(project, id)).toEqual(all('current'));
      const before = project.snapshotOfFiles('contents');
      expectUpToDate(await exportOf(project, id));
      expect(project.snapshotOfFiles('contents')).toEqual(before);
    }
  });

  it('the manifest holds the four files of each preset, with hash and inputs', async () => {
    const project = await published([WIDE, UPRIGHT]);
    for (const { id } of [WIDE, UPRIGHT]) {
      const entries = entriesOf(project, id);
      expect(entries.map(({ kind }) => kind)).toEqual(KINDS);
      for (const [i, kind] of KINDS.entries()) {
        const data = fs.readFileSync(file(project, pathOf(kind, id)));
        expect(entries[i]).toMatchObject({ path: pathOf(kind, id), sha256: sha256Hex(data), bytes: data.length });
        expect(entries[i]?.inputs.map((input) => ('part' in input ? input.part : input.kind)).sort()).toEqual(
          ['execution-log', 'narration', 'narration-track', 'plugin-audio', 'screen-recording', 'timeline', 'titles']);
      }
    }
  });

  it('prints the progress, then the facts of the video, and the thumbnail last', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writePreset(WIDE.id, WIDE);
    const lines = (await exportOf(project, WIDE.id)).out.trimEnd().split('\n');
    expect(lines.filter((l) => l.startsWith('rendering ')).at(-1)).toBe('rendering 100 %');
    const facts = lines.filter((l) => !l.startsWith('rendering '));
    expect(facts.map((l) => l.split(':')[0]))
      .toEqual(['video', 'duration', 'loudness', 'true peak', 'gains', 'FFmpeg', 'thumbnail']);
    expect(facts[0]).toBe('video: publish/example-wide/video.mp4');
    expect(facts.at(-1)).toBe('thumbnail: publish/example-wide/thumbnail.jpg');
  });

  it('the assembly has the values of the preset and says that there is no edit list (FR-051)', async () => {
    const project = await published([UPRIGHT]);
    const { format, settings } = assemblyOf(project, UPRIGHT.id);
    expect(format).toMatchObject({ width: 1080, height: 1920, frameRate: 30, audioBitRate: 128_000, editList: false });
    expect(settings).toMatchObject({ output: UPRIGHT.output, targetLufs: -16, truePeakDbtp: -2 });
  });

  it('of what shapes the sound, two presets differ only in loudness, true peak and bit rate (FR-045)', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    const bitRates: unknown[] = [];
    for (const preset of [WIDE, UPRIGHT]) {
      writePreset(preset.id, preset);
      const { fake } = await exportOf(project, preset.id);
      bitRates.push(fake.callsOf('encode').map(({ args }) => args[args.indexOf('-b:a') + 1]));
    }
    expect(bitRates).toEqual([['384000'], ['128000']]);
    const [wide, upright] = [assemblyOf(project, WIDE.id), assemblyOf(project, UPRIGHT.id)];
    expect(upright.audio).toEqual(wide.audio);
    const others = ({ settings, format }: Assembly): object => ({
      settings: { ...settings, output: null, targetLufs: null, truePeakDbtp: null },
      codec: format.audioCodec, rate: format.audioRate });
    expect(others(upright)).toEqual(others(wide));
  });
});

describe('what makes all four again (FR-048, FR-049)', () => {
  it.each<[string, (project: AssemblyTestProject) => void | Promise<void>]>([
    ['another size', () => {
      writePreset(WIDE.id, { ...WIDE, output: { ...WIDE.output, size: { width: 1280, height: 720 } } });
    }],
    ['another loudness', () => {
      writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    }],
    ['another audio bit rate', () => {
      writePreset(WIDE.id, { ...WIDE, audioBitRate: 128_000 });
    }],
    ['another title', (project) => project.editDemo((demo) => ({ ...demo, title: 'Another title' }))],
    ['a new recording', (project) => project.replaceRecording('one', 'video', 'recorded')],
  ])('%s: all four are stale, and one export makes them current', async (_what, change) => {
    const project = await published();
    await change(project);
    expect(await statesOf(project)).toEqual(all('stale'));
    expectRendered(await exportOf(project, WIDE.id));
    expect(await statesOf(project)).toEqual(all('current'));
    expectUpToDate(await exportOf(project, WIDE.id));
  });

  it.each<[string, PublishedKind, 'modified' | 'missing']>([
    ['an edited thumbnail', 'published-thumbnail', 'modified'],
    ['an edited SRT', 'published-subtitles', 'modified'],
    ['an edited video', 'published-video', 'modified'],
    ['a deleted thumbnail', 'published-thumbnail', 'missing'],
  ])('%s: %s is %s, and the next export makes all four', async (_what, kind, state) => {
    const project = await published();
    const before = treeOf(project, ['publish']);
    if (state === 'missing') fs.rmSync(file(project, pathOf(kind)));
    else fs.appendFileSync(file(project, pathOf(kind)), 'edited\n');
    expect(await statesOf(project)).toEqual(KINDS.map((k) => (k === kind ? state : 'current')));

    expectRendered(await exportOf(project, WIDE.id));
    expect(await statesOf(project)).toEqual(all('current'));
    expect(treeOf(project, ['publish']), 'the same bytes as before').toEqual(before);
  });
});

/** In the order in which they are moved. */
const NAMES = ['video.mp4', 'thumbnail.jpg', 'subtitles.srt', 'assembly.json'] as const;
const FOLDER = `publish/${WIDE.id}`;
type Move = readonly [from: string, to: string];
const aside = (name: string): Move => [`${FOLDER}/${name}`, `publish/.work/previous/${name}`];
const intoPlace = (name: string): Move => [`publish/.work/${name}`, `${FOLDER}/${name}`];
const arrow = ([from, to]: Move): string => `${from} -> ${to}`;

describe('the order of the calls (plan section 2.1)', () => {
  it('thumbnail, video, the earlier files aside with the video first, the new ones into place, then the entries', async () => {
    const project = await published();
    fs.writeFileSync(file(project, `${FOLDER}/notes.txt`), 'mine');
    writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    const manifest = hashOf(project, 'project.json');

    const outcome = await exportOf(project, WIDE.id);
    expectRendered(outcome);
    expect(outcome.steps.filter((s) => s.includes(' -> ') || ['call thumbnail', 'call render'].includes(s))).toEqual([
      'call thumbnail',
      'render/.work/thumbnail.jpg -> publish/.work/thumbnail.jpg',
      'call render',
      'render/.work/video.mp4 -> publish/.work/video.mp4',
      ...NAMES.map((name) => arrow(aside(name))),
      ...NAMES.map((name) => arrow(intoPlace(name))),
    ]);
    expect(outcome.manifests, 'nothing is recorded before the last move').toEqual(new Set([manifest]));
    expect(fs.existsSync(file(project, LOCK))).toBe(false);
    expect(fs.readFileSync(file(project, `${FOLDER}/notes.txt`), 'utf8'), 'a file of the user').toBe('mine');
  });
});

describe('an export that fails or is stopped leaves the earlier files and entries', () => {
  /** Exports a published project again, with other settings, and compares it with what it was. */
  async function expectKept(options: ExportOptions, code: ExitCode, err: RegExp): Promise<void> {
    const project = await published();
    writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    const before = project.snapshotOfFiles('contents'); // without a lock
    const outcome = await exportOf(project, WIDE.id, options);
    expect(outcome.code, outcome.err).toBe(code);
    expect(outcome.err).toMatch(err);
    expect(outcome.out).not.toMatch(/^(video|thumbnail): /m);
    expect(project.snapshotOfFiles('contents')).toEqual(before);
  }

  it.each(['probe', 'thumbnail probe'] as const)('a failed check: %s', async (wrong) => {
    const fake = fakeFfmpeg({ editProbe: (answer, kind) => {
      const [stream] = answer.streams;
      if (kind === wrong && stream !== undefined) stream['width'] = 2;
    } });
    await expectKept({ fake }, 4, /^krate-demo export: check_failed: [^]*width is 2, expected 1920/);
  });

  it.each(['thumbnail', 'render'] as const)('a stop during the call: %s', async (kind) => {
    const signals = testSignals();
    const fake = fakeFfmpeg({ on: { [kind]: () => {
      signals.stop();
      return { ended: 'stopped' };
    } } });
    await expectKept({ fake, signals }, 5, /^krate-demo export: stopped: .+\n$/);
  });

  it('a stop after the last check, before the first move', async () => {
    const signals = testSignals();
    await expectKept({ signals, onRename: async (_from, to, rename) => {
      await rename();
      if (to === 'publish/.work/video.mp4') signals.stop();
    } }, 5, /^krate-demo export: stopped: .+\n$/);
  });
});

describe('a file that cannot be replaced (FR-047)', () => {
  const EPERM = 'EPERM: operation not permitted, rename';
  const refuse = (...moves: readonly Move[]): ExportOptions => ({
    onRename: (from, to, rename) => (moves.some((move) => arrow(move) === arrow([from, to]))
      ? Promise.reject(Object.assign(new Error(EPERM), { code: 'EPERM' })) : rename()),
  });
  /** The first `record` throws, because a recording changes after the last move. */
  const refuseRecord = (project: AssemblyTestProject): ExportOptions => ({ onRename: async (_from, to, rename) => {
    await rename();
    if (to === `${FOLDER}/assembly.json`) await project.replaceRecording('one', 'audio', 'changed');
  } });

  it.each([...NAMES.map((name) => ['aside', name, aside(name)] as const),
    ...NAMES.map((name) => ['into place', name, intoPlace(name)] as const)])(
    'the move %s of %s: the earlier four files and project.json are unchanged', async (_way, name, move) => {
      const project = await published();
      writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
      const before = project.snapshotOfFiles('contents');
      const outcome = await exportOf(project, WIDE.id, refuse(move));
      expect(outcome.code).toBe(4);
      expect(outcome.err).toBe(`krate-demo export: write_failed: ${FOLDER}/${name} could not be replaced: ${EPERM}; `
        + 'another program may have it open\n');
      expect(project.snapshotOfFiles('contents')).toEqual(before);
    });

  it('the first entry: the same', async () => {
    const project = await published();
    writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    const before = treeOf(project, ['publish', 'project.json']);
    const outcome = await exportOf(project, WIDE.id, refuseRecord(project));
    expect(outcome.code).toBe(4);
    expect(outcome.err)
      .toMatch(/^krate-demo export: write_failed: publish\/example-wide\/assembly\.json could not be recorded: .+\n$/);
    expect(treeOf(project, ['publish', 'project.json'])).toEqual(before);
  });

  it.each([...NAMES, 'the first entry'])('on a first export no published file is left: %s', async (what) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writePreset(WIDE.id, WIDE);
    const outcome = await exportOf(project, WIDE.id,
      what === 'the first entry' ? refuseRecord(project) : refuse(intoPlace(what)));
    expect(outcome.code).toBe(4);
    expect(outcome.err).toMatch(/^krate-demo export: write_failed: publish\/example-wide\/.+\n$/);
    expect(fs.readdirSync(file(project, FOLDER))).toEqual([]);
    expect(entriesOf(project)).toEqual([]);
  });

  it('an earlier file that cannot be moved back is named too, and the others are back', async () => {
    const project = await published();
    writePreset(WIDE.id, { ...WIDE, targetLufs: -16 });
    const others = ['video.mp4', 'subtitles.srt', 'assembly.json'].map((name) => `${FOLDER}/${name}`);
    const before = treeOf(project, others);
    const outcome = await exportOf(project, WIDE.id,
      refuse(intoPlace('subtitles.srt'), ['publish/.work/previous/thumbnail.jpg', `${FOLDER}/thumbnail.jpg`]));
    expect(outcome.code).toBe(4);
    expect(outcome.err).toContain(`write_failed: ${FOLDER}/subtitles.srt could not be replaced: `);
    expect(outcome.err).toMatch(/; publish\/example-wide\/thumbnail\.jpg could not be put back\n$/);
    expect(treeOf(project, others)).toEqual(before);

    expect(await statesOf(project)).toEqual(['stale', 'stale', 'missing', 'stale']);
    expectRendered(await exportOf(project, WIDE.id));
    expect(await statesOf(project)).toEqual(all('current'));
  });
});

describe('the same refusals as the default export (FR-045)', () => {
  it.each<[string, ExitCode, RegExp, (project: AssemblyTestProject) => void | Promise<void>]>([
    ['a missing voice', 1, /one_voice/, (project) => {
      fs.rmSync(file(project, expectedPath('voice-audio', 'one_voice')));
    }],
    ['a stale recording', 1, /^segment one: .*screen-recording is stale/, (project) => project.editDemo((demo) => ({
      ...demo, targetDurationMs: 2001,
      segments: demo.segments.map((s) => ({ ...s, actions: [{ type: 'wait', durationMs: 2001 }] })),
    }))],
    ['a held lock', 6, /lock_held/, (project) => {
      const lock: RunLock = { schemaVersion: 1, runId: TEST_RUN_ID, pid: process.pid, startedAt: '2026-12-27T10:00:00.000Z',
        commandLine: ['krate-demo', 'run'] };
      fs.writeFileSync(file(project, LOCK), JSON.stringify(lock));
    }],
  ])('%s', async (_what, code, err, plant) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writePreset(WIDE.id, WIDE);
    await plant(project);
    const before = project.snapshotOfFiles('contents');
    const plain = await exportOf(project, null);
    const preset = await exportOf(project, WIDE.id);
    expect({ code: plain.code, out: plain.out, steps: plain.steps }).toEqual({ code, out: '', steps: [] });
    expect(plain.err).toMatch(err);
    expect({ code: preset.code, out: preset.out, err: preset.err, steps: preset.steps })
      .toEqual({ code, out: '', err: plain.err, steps: [] });
    expect(project.snapshotOfFiles('contents')).toEqual(before);
  });
});

describe('the default export and a preset export leave each other alone (FR-049)', () => {
  it('the default export leaves publish/ alone, also with a broken publish/<id>/assembly.json', async () => {
    const project = await published();
    await project.editDemo((demo) => ({ ...demo, title: 'Another title' }));
    const before = treeOf(project, ['publish']);
    expect(await exportOf(project, null)).toMatchObject({ code: 0, err: '' });
    expect(treeOf(project, ['publish'])).toEqual(before);

    fs.writeFileSync(file(project, pathOf('published-assembly')), '{ nonsense');
    await project.editDemo((demo) => ({ ...demo, title: 'A third title' }));
    const broken = treeOf(project, ['publish']);
    const outcome = await exportOf(project, null);
    expect(outcome).toMatchObject({ code: 0, err: '' });
    expect(outcome.fake.callsOf('render')).toHaveLength(1);
    expect(treeOf(project, ['publish'])).toEqual(broken);
  });

  it('a preset export leaves render/ and media/subtitles.srt alone, and shares the narration track', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writePreset(UPRIGHT.id, UPRIGHT);
    expect((await exportOf(project, null)).code).toBe(0);
    const DEFAULT = ['render', 'media/subtitles.srt', 'media/narration.wav'];
    const before = treeOf(project, DEFAULT);
    expectRendered(await exportOf(project, UPRIGHT.id));
    expect(treeOf(project, DEFAULT)).toEqual(before);
    expectUpToDate(await exportOf(project, null));
  });
});

describe('the length limit (SC-021, FR-046)', () => {
  it('exactly as long, one frame more', async () => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writePreset(WIDE.id, { ...WIDE, maxDurationMs: 9000 });
    expectRendered(await exportOf(project, WIDE.id));
    expect(assemblyOf(project).totalFrames).toBe(540); // 9000 ms at 60 fps

    project.writeSettings({ schemaVersion: 1, openingTitleMs: 3017 });
    const before = project.snapshotOfFiles('contents');
    const outcome = await exportOf(project, WIDE.id);
    expect({ code: outcome.code, out: outcome.out, err: outcome.err }).toEqual({ code: 1, out: '',
      err: 'the video is 9.017 s long (cards 7.017 s), Example wide takes at most 9 s; nothing was rendered\n' });
    expect(outcome.fake.calls).toEqual([]);
    expect(project.snapshotOfFiles('contents')).toEqual(before);

    writePreset(WIDE.id, { ...WIDE, maxDurationMs: 9017 });
    expectRendered(await exportOf(project, WIDE.id));
    expect(assemblyOf(project).totalFrames).toBe(541);
  });
});

describe('the settings a preset replaces (FR-044)', () => {
  it('one line for each member that both set, with both values, and none without such a member', async () => {
    const project = await buildAssemblyProject(temp.path,
      { ...ONE, settings: { schemaVersion: 1, targetLufs: -20, output: { frameRate: 30 }, loweringDb: 6 } });
    writePreset(WIDE.id, WIDE);
    const outcome = await exportOf(project, WIDE.id);
    expectRendered(outcome);
    expect(outcome.out.split('\n').filter((line) => line.includes('render-configuration.json'))).toEqual([
      'targetLufs: -14 of the preset example-wide replaces -20 of render-configuration.json',
      'output.frameRate: 60 of the preset example-wide replaces 30 of render-configuration.json',
    ]);
    expect(assemblyOf(project).settings).toMatchObject({ targetLufs: -14, loweringDb: 6, output: { frameRate: 60 } });

    project.writeSettings({ schemaVersion: 1, loweringDb: 6 });
    expectUpToDate(await exportOf(project, WIDE.id)); // the same settings in effect
  });
});

describe('a preset that cannot be used (FR-040, FR-043)', () => {
  it.each<[string, object | string, string]>([
    ['no JSON', '{ nonsense', 'publishing/example-wide.json: not UTF-8 JSON: '],
    ['a broken shape', { ...WIDE, audioBitRate: 1 },
      'publishing/example-wide.json at /audioBitRate: must be one of [128000,256000,384000]\n'],
    ['version 2', { ...WIDE, schemaVersion: 2 },
      'publishing/example-wide.json at /schemaVersion: schemaVersion 2, this build reads 1\n'],
    ['the member drawSubtitles (SC-036)', { ...WIDE, drawSubtitles: false },
      'publishing/example-wide.json at /drawSubtitles: is not a known member\n'],
  ])('%s: exit 1 with file and place, nothing written; the default export and status still work', async (_what, content, problem) => {
    const project = await published();
    writePreset(WIDE.id, content);
    const before = project.snapshotOfFiles('full'); // with the dates: not even a lock was made
    const outcome = await exportOf(project, WIDE.id);
    expect({ code: outcome.code, out: outcome.out, steps: outcome.steps }).toEqual({ code: 1, out: '', steps: [] });
    expect(outcome.err.startsWith(`krate-demo export: ${problem}`), outcome.err).toBe(true);
    expect(outcome.err.trimEnd()).not.toContain('\n');
    expect(project.snapshotOfFiles('full')).toEqual(before);

    expect(await exportOf(project, null)).toMatchObject({ code: 0, err: '' });
    const lines = await statusLines(project);
    expect(lines.filter((l) => l.startsWith(`the settings of publish/${WIDE.id}/ were not checked: publishing/`))).toHaveLength(1);
    expect(lines).toContain('current final-video render/final-demo.mp4');
    expect(await statesOf(project)).toEqual(all('current'));
  });

  it.each(['nothing', 'Example-Wide', '../x', '..\\x', ''])('the unknown ID "%s": exit 2 and the list', async (id) => {
    const project = await buildAssemblyProject(temp.path, ONE);
    writePreset(WIDE.id, WIDE);
    writePreset(UPRIGHT.id, UPRIGHT);
    fs.writeFileSync(path.join(temp.path, 'x.json'), JSON.stringify({ ...WIDE, id: 'x' })); // what `../x` would reach
    const before = project.snapshotOfFiles('full');
    const outcome = await exportOf(project, id);
    expect({ code: outcome.code, out: outcome.out, err: outcome.err, steps: outcome.steps }).toEqual({ code: 2, out: '',
      err: `krate-demo export: unknown preset '${id}', the presets are:\n`
        + 'example-upright: Example upright\nexample-wide: Example wide\n', steps: [] });
    expect(project.snapshotOfFiles('full')).toEqual(before);
  });
});

describe('subtitles (SC-036, FR-053)', () => {
  it.each([[{ drawSubtitles: false }, false], [{}, true]] as const)('%j in render-configuration.json, for both presets', async (members, drawn) => {
    const project = await published([WIDE, UPRIGHT], { ...ONE, settings: { schemaVersion: 1, ...members } });
    for (const { id } of [WIDE, UPRIGHT]) {
      expect(assemblyOf(project, id).texts.some(({ role }) => role === 'subtitle'), id).toBe(drawn);
      expect(textOf(project, 'published-subtitles', id)).toMatch(/^1\n00:00:03,\d{3} --> /);
    }
  });
});
