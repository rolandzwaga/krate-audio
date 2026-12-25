// SC-029 and SC-030 (specs/krate-demo-phase15/tasks.md T064; FR-032, FR-052, FR-059, FR-068 to FR-070): what an `export`
// without `render-configuration.json` puts into the assembly, and the encoders its FFmpeg calls name.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { RENDER_CONFIGURATION_FILE } from '../../src/assembly/configuration.ts';
import type { Assembly } from '../../src/assembly/index.ts';
import { exportCommand } from '../../src/cli/export.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import type { AssemblyTestProject } from '../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import type { FakeFfmpeg, FfmpegCallKind } from '../helpers/fake-ffmpeg.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p15-defaults-');

/** `settings` is the configuration file; without it there is none. */
const projectWith = (settings?: unknown): Promise<AssemblyTestProject> => buildAssemblyProject(temp.path,
  { segments: [{ id: 'one', contentMs: 2000, voice: { durationMs: 1200 } }], settings });

async function exported(settings?: unknown): Promise<{
  readonly project: AssemblyTestProject; readonly assembly: Assembly; readonly fake: FakeFfmpeg;
}> {
  const project = await projectWith(settings);
  expect(fs.existsSync(path.join(project.dir, RENDER_CONFIGURATION_FILE))).toBe(settings !== undefined);
  const fake = fakeFfmpeg();
  const io = project.io();
  const code = await exportCommand([project.dir], io, project.deps(fake));
  expect({ code, err: io.err() }).toEqual({ code: 0, err: '' });
  const assembly = JSON.parse(fs.readFileSync(path.join(project.dir, 'render', 'assembly.json'), 'utf8')) as Assembly;
  return { project, assembly, fake };
}

/** The value after each `option` in the only call of this kind. */
function valuesIn(fake: FakeFfmpeg, kind: FfmpegCallKind, option: string): readonly (string | undefined)[] {
  const calls = fake.callsOf(kind);
  expect(calls).toHaveLength(1);
  return calls.flatMap(({ args }) => args.flatMap((arg, i) => (arg === option ? [args[i + 1]] : [])));
}

/** Every codec that any call names, sorted: `-c`, `-codec`, `-vcodec` and `-acodec`, with or without a stream. */
function codecsNamed({ calls }: FakeFfmpeg): readonly (string | undefined)[] {
  const named = calls.flatMap(({ args }) =>
    args.flatMap((arg, i) => (/^-(c|codec|vcodec|acodec)(:|$)/.test(arg) ? [args[i + 1]] : [])));
  return [...new Set(named)].sort();
}

describe('defaults without a configuration file (SC-029)', () => {
  it('the assembly holds the target, the peak, the lowering and the drawn subtitles', async () => {
    const { assembly } = await exported();
    expect(assembly.settings).toMatchObject({ targetLufs: -14, truePeakDbtp: -1, loweringDb: 12, drawSubtitles: true });
    expect(Math.min(...assembly.audio.gainCurve.map((point) => point.db))).toBe(-12);
    expect(assembly.texts.some((text) => text.role === 'subtitle')).toBe(true);
  });

  it('the closing lines are the plugin name and then the vendor of the snapshot', async () => {
    const { project, assembly } = await exported();
    const { name, vendor } = project.snapshot.plugin;
    expect(name).not.toBe(vendor);
    expect(assembly.settings.closingLines).toEqual([name, vendor]);
    const drawn = assembly.texts.filter((text) => text.role === 'closing_line').sort((a, b) => a.y - b.y);
    expect(drawn.map((text) => text.lines.join(' '))).toEqual([name, vendor]);
  });
});

describe('the encoder (SC-030)', () => {
  it.each([
    ['no configuration file', undefined, 'libx264'],
    ['the codec hevc', { schemaVersion: 1, output: { codec: 'hevc' } }, 'libx265'],
  ] as const)('%s: a software encoder with CRF 18, and AAC at 256 kbit/s', async (_name, settings, encoder) => {
    const { assembly, fake } = await exported(settings);
    expect(assembly.format).toMatchObject({ crf: 18, audioCodec: 'aac', audioBitRate: 256_000 });

    expect(valuesIn(fake, 'render', '-c:v')).toEqual([encoder]);
    expect(valuesIn(fake, 'render', '-crf')).toEqual(['18']);
    expect(valuesIn(fake, 'render', '-c:a')).toEqual(['copy']); // the audio of the encode call
    expect(valuesIn(fake, 'encode', '-c:a')).toEqual(['aac']);
    expect(valuesIn(fake, 'encode', '-b:a')).toEqual(['256000']);

    // The complete list, so no call names a hardware encoder, whatever it is called.
    expect(codecsNamed(fake)).toEqual(['aac', 'copy', encoder]);
    const hardware = /_(nvenc|qsv|amf|mf|vaapi|vulkan|d3d12va)$/;
    expect(fake.calls.flatMap(({ args }) => args.filter((arg) => hardware.test(arg)))).toEqual([]);
  });

  it.each([['crf', 20], ['audioBitRate', 128_000]] as const)(
    'a configuration with %s is exit 2, names the member and changes no file', async (member, value) => {
      const project = await projectWith({ schemaVersion: 1, [member]: value });
      const before = project.snapshotOfFiles('full');
      const fake = fakeFfmpeg();
      const io = project.io();
      const code = await exportCommand([project.dir], io, project.deps(fake));
      expect({ code, out: io.out(), err: io.err() }).toEqual({ code: 2, out: '',
        err: `krate-demo export: ${RENDER_CONFIGURATION_FILE} at /${member}: is not a known member\n` });
      expect(fake.calls).toEqual([]);
      expect(project.snapshotOfFiles('full')).toEqual(before);
    });
});
