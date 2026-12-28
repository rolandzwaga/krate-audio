// One render (specs/krate-demo-phase15/tasks.md T031; plan section 3.7, steps 1 to 9; SC-005, the renderer's half of
// SC-006 and SC-027; FR-012, FR-013, FR-019, FR-054), on the fake FFmpeg and the hand-made assembly folder.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { BACKGROUND, WORK_DIR } from '../../src/assembly/constants.ts';
import { nodeRenderFs } from '../../src/assembly/deps.ts';
import type { RenderDeps, RenderFs } from '../../src/assembly/deps.ts';
import { AssemblyError } from '../../src/assembly/errors.ts';
import type { AssemblyErrorCode } from '../../src/assembly/errors.ts';
import type { Assembly, RenderJob, RenderResult } from '../../src/assembly/index.ts';
import { renderAssembly } from '../../src/assembly/render.ts';
import { systemClock } from '../../src/host/clock.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { ASSEMBLY_PATH, writeAssemblyFolder } from '../helpers/assembly-files.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg, FakeFfmpegOptions } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const OUTPUT = 'render/final-demo.mp4';
const OLD_VIDEO = 'the video of the last export';
const PICTURE = 'media/segments/cutoff/screen-recording.mkv';
const SOUND = 'media/segments/envelope/plugin-audio.wav';
/** What a project has beside the assembly and the files it names. */
const UNNAMED = ['demo.json', 'project.json', 'render-configuration.json', 'plugin/metadata.json',
  'execution/segments/cutoff/execution-log.json', 'media/subtitles.srt'];

describe('renderAssembly', () => {
  const temp = useTempDir('krate-demo-p15-render-');

  interface Folder {
    readonly projectDir: string; readonly assembly: Assembly;
    readonly at: (relative: string) => string;
  }

  /** The hand-made folder with the video of an earlier render. */
  function folder(): Folder {
    const { projectDir, assembly } = writeAssemblyFolder(path.join(temp.path, 'project'));
    const at = (relative: string): string => path.join(projectDir, relative);
    fs.writeFileSync(at(OUTPUT), OLD_VIDEO);
    return { projectDir, assembly, at };
  }

  function render({ projectDir }: Folder, fake: FakeFfmpeg, more: Partial<RenderJob & RenderDeps> = {}): Promise<RenderResult> {
    const { run = fake.run, clock = systemClock, fs: files = nodeRenderFs, ...job } = more;
    return renderAssembly({
      projectDir, assemblyPath: ASSEMBLY_PATH, outputPath: OUTPUT, env: { MARK: 'passed on' },
      tools: { ffmpeg: 'C:/tools/ffmpeg.exe', ffprobe: 'C:/tools/ffprobe.exe' }, signal: new AbortController().signal,
      onProgress: () => undefined, ...job,
    }, { run, clock, fs: files });
  }

  const outputOf = ({ at }: Folder): string => fs.readFileSync(at(OUTPUT), 'utf8');

  /** The render fails with this code; the earlier video is as it was and no work folder is left. Gives the message. */
  async function failure(project: Folder, code: AssemblyErrorCode, result: Promise<unknown>): Promise<string> {
    const error: unknown = await result.then(() => null, (reason: unknown) => reason);
    if (!(error instanceof AssemblyError)) throw new Error(`no AssemblyError but ${String(error)}`);
    expect(error.code, error.message).toBe(code);
    expect(outputOf(project)).toBe(OLD_VIDEO);
    expect(fs.existsSync(project.at(WORK_DIR))).toBe(false);
    return error.message;
  }

  /** The real file operations; one fails with a system error of this code where `when` says so. */
  function failingFs(code: string, when: (operation: keyof RenderFs, name: string) => boolean): RenderFs {
    const check = (operation: keyof RenderFs, file: string): void => {
      if (when(operation, path.basename(file))) throw Object.assign(new Error(`${code}: scripted`), { code });
    };
    return {
      writeFile: async (file, data) => {
        check('writeFile', file);
        await nodeRenderFs.writeFile(file, data);
      },
      append: async (file, data) => {
        check('append', file);
        await nodeRenderFs.append(file, data);
      },
      rename: async (from, to) => {
        check('rename', to);
        await nodeRenderFs.rename(from, to);
      },
      mkdir: async (dir) => {
        check('mkdir', dir);
        await nodeRenderFs.mkdir(dir);
      },
      rm: async (file) => {
        check('rm', file);
        await nodeRenderFs.rm(file);
      },
    };
  }

  describe('a render that succeeds', () => {
    it('replaces the video, removes the work folder and runs the tools in the order of the plan', async () => {
      const project = folder();
      const fake = fakeFfmpeg();
      await render(project, fake);
      expect(outputOf(project)).toMatch(/^fake video /);
      expect(fs.readdirSync(project.at('render')).sort()).toEqual(['assembly.json', 'final-demo.mp4']);
      const kinds = fake.calls.map((call) => call.kind);
      expect(kinds[0]).toBe('version');
      expect(kinds.filter((kind) => kind === 'version')).toHaveLength(1);
      expect(kinds.slice(-4)).toEqual(['verify', 'render', 'probe', 'full decode']);
      for (const call of fake.calls) expect(call).toMatchObject({ cwd: project.at(WORK_DIR), env: { MARK: 'passed on' } });
    });

    it('its result comes from the audio step, the version call and the assembly', async () => {
      const project = folder();
      const fake = fakeFfmpeg({ levels: {
        'plugin measurement': [{ lufs: -40 }], 'voice measurement': [{ lufs: -20.5 }], 'mix measurement': [{ lufs: -15 }, {}],
        verify: [{ lufs: -14, peakDb: -0.5 }, { lufs: -14.25, peakDb: -1.25 }],
      } });
      expect(await render(project, fake)).toEqual({
        durationMs: (271 * 1000) / 60, frames: 271, loudnessLufs: -14.25, truePeakDbtp: -1.25,
        gainsDb: { voice: 6.5, plugin: 24, mix: 1 }, limiterDbtp: -2, encodes: 2,
        ffmpegVersion: 'ffmpeg version 9.1-fake Copyright (c) 2000-2026 the FFmpeg developers',
        warnings: [expect.stringContaining('very quiet')],
      });
    });

    it('a work folder that a dead process left is removed first', async () => {
      const project = folder();
      const stale = path.join(project.at(WORK_DIR), 'deep', 'video.mp4');
      fs.mkdirSync(path.dirname(stale), { recursive: true });
      fs.writeFileSync(stale, 'old');
      let seen: boolean | undefined;
      await render(project, fakeFfmpeg({ on: { version: () => {
        seen = fs.existsSync(path.dirname(stale));
        return undefined;
      } } }));
      expect(seen).toBe(false);
      expect(fs.existsSync(project.at(WORK_DIR))).toBe(false);
    });

    it.each([
      ['the last report is the last frame', [10, 200, 271], [10, 200, 271]],
      ['the last report is early', [10, 200], [10, 200, 271]],
      ['a report goes back, and one is too high', [100, 90, 100, 300], [100, 271]],
      ['no report', [], [271]],
    ])('the progress never goes back and ends at the last frame: %s', async (_name, frames, expected) => {
      const project = folder();
      const fake = fakeFfmpeg();
      const reported: (readonly [number, number])[] = [];
      await render(project, fake, {
        // The render call makes these reports instead of the fake's.
        run: (job, clock) => {
          const { onFrame, ...rest } = job;
          for (const frame of onFrame === undefined ? [] : frames) onFrame?.(frame);
          return fake.run(rest, clock);
        },
        onProgress: (done, total) => {
          reported.push([done, total]);
        },
      });
      expect(reported).toEqual(expected.map((done) => [done, 271]));
    });

    it('a work folder that cannot be removed afterwards is a warning, since the video is in place', async () => {
      const project = folder();
      let removals = 0;
      const files = failingFs('EBUSY', (operation) => {
        if (operation === 'rm') removals += 1;
        return operation === 'rm' && removals > 1;
      });
      const { warnings } = await render(project, fakeFfmpeg(), { fs: files });
      expect(warnings).toEqual([expect.stringMatching(/render\/\.work.*EBUSY/)]);
      expect(outputOf(project)).toMatch(/^fake video /);
    });
  });

  describe('SC-005: only the assembly and the files it names', () => {
    /** Renders, and gives the calls, the hash of everything written, and the video. */
    async function traced(project: Folder) {
      const fake = fakeFfmpeg();
      const written: (readonly [string, string])[] = [];
      const note = (file: string, data: string | Uint8Array): void => {
        written.push([path.basename(file), sha256Hex(data)]);
      };
      await render(project, fake, { fs: {
        ...nodeRenderFs,
        writeFile: async (file, data) => {
          note(file, data);
          await nodeRenderFs.writeFile(file, data);
        },
        append: async (file, data) => {
          note(file, data);
          await nodeRenderFs.append(file, data);
        },
      } });
      const calls = fake.calls.map(({ kind, exe, args, cwd }) => ({ kind, exe, args, cwd }));
      return { calls, written, video: outputOf(project) };
    }

    it('without the demo file, the logs, the manifest and the configuration it does exactly the same', async () => {
      const project = folder();
      for (const file of UNNAMED) {
        fs.mkdirSync(path.dirname(project.at(file)), { recursive: true });
        fs.writeFileSync(project.at(file), 'not what its name says');
      }
      const first = await traced(project);
      for (const file of UNNAMED) fs.rmSync(project.at(file));
      for (const dir of ['execution', 'plugin']) fs.rmSync(project.at(dir), { recursive: true });
      const second = await traced(project);
      expect(second).toEqual(first);
      expect(first.written.map(([name]) => name))
        .toEqual(expect.arrayContaining(['graph.txt', 'text.ass', 'chapters.txt', 'plugin.f32', 'mix.f32']));
    });

    it('every input is a local file relative to the work folder, and no argument holds a text of the video', async () => {
      const project = folder();
      const { calls } = await traced(project);
      let inputs = 0;
      for (const { args, cwd } of calls) {
        for (const [i, arg] of args.entries()) {
          if (arg !== '-i') continue;
          inputs += 1;
          const file = args[i + 1] ?? '';
          const optionsOfInput = args.slice(args.lastIndexOf('-i', i - 1) + 1, i).join(' ');
          expect(optionsOfInput).toContain('-protocol_whitelist file ');
          expect(path.isAbsolute(file)).toBe(false);
          expect(path.relative(project.projectDir, path.resolve(cwd, file)).split(path.sep)[0]).toMatch(/^(media|render)$/);
        }
      }
      expect(inputs).toBeGreaterThan(8);

      const { texts, cues, chapters, settings } = project.assembly;
      const all = calls.flatMap(({ args }) => args).join('\n');
      for (const text of [...texts.flatMap((t) => t.lines), ...cues.flatMap((c) => c.lines),
        ...chapters.map((c) => c.title), ...settings.closingLines]) expect(all).not.toContain(text);
    });

    it('the graph, the texts and the chapters are there for the render call', async () => {
      const project = folder();
      const read = new Map<string, string>();
      await render(project, fakeFfmpeg({ on: { render: ({ cwd }) => {
        for (const file of ['graph.txt', 'text.ass', 'chapters.txt']) read.set(file, fs.readFileSync(path.join(cwd, file), 'utf8'));
        return undefined;
      } } }));
      expect(read.get('graph.txt')).toContain(BACKGROUND.replace('#', '0x'));
      expect(read.get('text.ass')).toContain('The cutoff opens slowly.');
      expect(read.get('chapters.txt')).toContain('title=The envelope');
    });
  });

  describe('input_changed', () => {
    const cases: readonly (readonly [string, string, (project: Folder) => void])[] = [
      ['a missing picture', PICTURE, ({ at }) => {
        fs.rmSync(at(PICTURE));
      }],
      ['a changed WAV', SOUND, ({ at }) => {
        fs.appendFileSync(at(SOUND), 'x');
      }],
      ['a folder in place of the narration track', 'media/narration.wav', ({ at }) => {
        fs.rmSync(at('media/narration.wav'));
        fs.mkdirSync(at('media/narration.wav'));
      }],
      ['a path that leaves the project through a junction, with the right bytes behind it', 'media/segments/cutoff/',
        ({ at }) => {
          const outside = path.join(temp.path, 'outside');
          fs.renameSync(at('media/segments/cutoff'), outside);
          temp.junction(at('media/segments/cutoff'), outside);
        }],
    ];

    it.each(cases)('%s starts no tool', async (_name, file, change) => {
      const project = folder();
      change(project);
      const fake = fakeFfmpeg();
      expect(await failure(project, 'input_changed', render(project, fake))).toContain(file);
      expect(fake.calls).toEqual([]);
    });

    it.each(['render', 'full decode'] as const)('a file changed during the %s', async (kind) => {
      const project = folder();
      const fake = fakeFfmpeg({ on: { [kind]: () => {
        fs.appendFileSync(project.at(PICTURE), 'x');
        return undefined;
      } } });
      expect(await failure(project, 'input_changed', render(project, fake))).toContain(PICTURE);
      expect(fake.callsOf('full decode')).toHaveLength(1);
    });
  });

  describe('an assembly that is refused starts no tool', () => {
    const cases: readonly (readonly [string, AssemblyErrorCode, (assembly: Assembly) => unknown])[] = [
      ['another version', 'assembly_version', (assembly) => ({ ...assembly, schemaVersion: 2 })],
      ['a member too many', 'assembly_invalid', (assembly) => ({ ...assembly, more: 1 })],
      // Nothing would check its bytes or its place.
      ['a recording that is not in the list of files', 'assembly_invalid',
        (assembly) => ({ ...assembly, files: assembly.files.filter((file) => file.path !== PICTURE) })],
    ];

    it.each(cases)('%s', async (_name, code, change) => {
      const project = folder();
      fs.writeFileSync(project.at(ASSEMBLY_PATH), JSON.stringify(change(project.assembly)));
      const fake = fakeFfmpeg();
      await failure(project, code, render(project, fake));
      expect(fake.calls).toEqual([]);
    });

    it('a missing file', async () => {
      const project = folder();
      fs.rmSync(project.at(ASSEMBLY_PATH));
      const fake = fakeFfmpeg();
      expect(await failure(project, 'assembly_invalid', render(project, fake))).toContain(ASSEMBLY_PATH);
      expect(fake.calls).toEqual([]);
    });
  });

  describe('every failure leaves the earlier video and no work folder', () => {
    it('peak_over_limit, after 4 encodes and without a picture render (SC-027)', async () => {
      const project = folder();
      const fake = fakeFfmpeg({ levels: { verify: [{ peakDb: 0 }] } });
      await failure(project, 'peak_over_limit', render(project, fake));
      expect(fake.callsOf('encode')).toHaveLength(4);
      expect(fake.callsOf('render')).toEqual([]);
    });

    const scripted: readonly (readonly [string, AssemblyErrorCode, FakeFfmpegOptions])[] = [
      ['the version call fails', 'tool_failed', { on: { version: () => ({ exitCode: 1 }) } }],
      ['FFmpeg cannot start', 'tool_failed', { on: { version: () => ({ ended: 'not_started' }) } }],
      ['the encoder fails', 'tool_failed', { on: { encode: () => ({ exitCode: 1 }) } }],
      ['the render fails', 'tool_failed', { on: { render: () => ({ exitCode: 1 }) } }],
      ['the render stalls', 'stalled', { on: { render: () => ({ ended: 'stalled' }) } }],
      ['the check fails', 'check_failed', { editProbe: ({ streams }) => {
        Object.assign(streams[0] ?? {}, { width: 1280 });
      } }],
    ];

    it.each(scripted)('%s', async (_name, code, options) => {
      const project = folder();
      await failure(project, code, render(project, fakeFfmpeg(options)));
    });

    it('a stop before the start', async () => {
      const project = folder();
      await failure(project, 'stopped', render(project, fakeFfmpeg(), { signal: AbortSignal.abort() }));
    });

    it('a stop during the render', async () => {
      const project = folder();
      const stop = new AbortController();
      const fake = fakeFfmpeg({ on: { render: () => {
        stop.abort();
        return undefined;
      } } });
      await failure(project, 'stopped', render(project, fake, { signal: stop.signal }));
    });

    it('a stop after the last tool has ended', async () => {
      const project = folder();
      const stop = new AbortController();
      const fake = fakeFfmpeg();
      await failure(project, 'stopped', render(project, fake, { signal: stop.signal, run: async (job, clock) => {
        const end = await fake.run(job, clock);
        if (fake.callsOf('full decode').length > 0) stop.abort();
        return end;
      } }));
    });

    it.each([
      ['mkdir', '.work'], ['writeFile', 'plugin.f32'], ['append', 'mix.f32'], ['writeFile', 'graph.txt'],
      ['writeFile', 'text.ass'], ['writeFile', 'chapters.txt'],
    ] as const)('a failed %s of %s', async (failing, name) => {
      const project = folder();
      const files = failingFs('ENOSPC', (operation, file) => operation === failing && file === name);
      const message = await failure(project, 'write_failed', render(project, fakeFfmpeg(), { fs: files }));
      expect(message).toContain(name);
      expect(message).toContain('ENOSPC');
    });

    it('an old work folder that cannot be removed: no tool starts', async () => {
      const project = folder();
      const fake = fakeFfmpeg();
      const files = failingFs('EBUSY', (operation) => operation === 'rm');
      expect(await failure(project, 'write_failed', render(project, fake, { fs: files }))).toContain(WORK_DIR);
      expect(fake.calls).toEqual([]);
    });

    it('a video that a player keeps open: the message names it', async () => {
      const project = folder();
      const files = failingFs('EPERM', (operation) => operation === 'rename');
      expect(await failure(project, 'write_failed', render(project, fakeFfmpeg(), { fs: files }))).toContain(OUTPUT);
    });
  });

  it('a video that is free again after a moment is replaced', async () => {
    const project = folder();
    let attempts = 0;
    const files = failingFs('EBUSY', (operation) => {
      if (operation === 'rename') attempts += 1;
      return operation === 'rename' && attempts < 3;
    });
    await render(project, fakeFfmpeg(), { fs: files });
    expect(attempts).toBe(3);
    expect(outputOf(project)).toMatch(/^fake video /);
  });
});
