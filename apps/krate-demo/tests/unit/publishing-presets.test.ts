// The publishing presets (specs/krate-demo-phase22/tasks.md T038; plan section 3.9; FR-040, FR-044, FR-048, FR-070;
// SC-017): the five shipped files, how a preset is read, laid over the project's settings and compared with the
// recorded assembly.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import type { RenderConfigurationFile } from '../../src/assembly/configuration.ts';
import type { EffectiveSettings, RecordedAssembly } from '../../src/assembly/index.ts';
import {
  DEFAULT_PUBLISHING_DIR, presetIds, publishedSettings, publishedStale, readPreset, replacedMembers,
} from '../../src/assembly/publishing.ts';
import type { PublishingPreset } from '../../src/assembly/publishing.ts';
import { readAssembly } from '../../src/assembly/schemas.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const PACKAGE_DIR = path.join(import.meta.dirname, '..', '..');
const PLUGINS_DIR = path.join(PACKAGE_DIR, '..', '..', 'plugins');

const PRESET: PublishingPreset = {
  schemaVersion: 1,
  id: 'example-site',
  destination: 'Example site',
  output: { size: { width: 1080, height: 1920 }, frameRate: 30, codec: 'h264' },
  aspectRatio: '9:16',
  audioBitRate: 128_000,
  targetLufs: -16,
  truePeakDbtp: -2,
  maxDurationMs: 90_000,
  source: { urls: ['https://example.com/limits'], readOn: '2026-12-26' },
};

/** Differs from `PRESET` in every member that a preset sets too. */
const PROJECT: EffectiveSettings = {
  openingTitleMs: 1000, closingCardMs: 2000, sectionTitleMs: 0, closingLines: ['One'], drawSubtitles: false,
  voiceLevelDb: -2, pluginLevelDb: 3, loweringDb: 6, targetLufs: -20, truePeakDbtp: -3,
  output: { size: { width: 2560, height: 1440 }, frameRate: 60, codec: 'hevc' },
};

describe('the shipped presets (SC-017)', () => {
  // The table of FR-041: size, shape, frame rate, codec, audio bit rate, loudness, true peak, longest video.
  const FR_041 = [
    ['instagram-reels', 1080, 1920, '9:16', 30, 'h264', 128_000, -14, -1, 15 * 60_000],
    ['square-post', 1080, 1080, '1:1', 30, 'h264', 256_000, -14, -1, 60_000],
    ['web', 1280, 720, '16:9', 30, 'h264', 256_000, -16, -1, 10 * 60_000],
    ['youtube', 1920, 1080, '16:9', 60, 'h264', 384_000, -14, -1, 15 * 60_000],
    ['youtube-shorts', 1080, 1920, '9:16', 60, 'h264', 384_000, -14, -1, 3 * 60_000],
  ] as const;

  const shipped = (id: string): PublishingPreset => {
    const read = readPreset(DEFAULT_PUBLISHING_DIR, id);
    if (!read.ok) throw new Error(`${read.file} at ${read.pointer}: ${read.message}`);
    return read.preset;
  };

  it('are the files of publishing/, and no other file is there', () => {
    const ids = FR_041.map(([id]) => id);
    expect(path.resolve(DEFAULT_PUBLISHING_DIR)).toBe(path.join(PACKAGE_DIR, 'publishing'));
    expect(presetIds(DEFAULT_PUBLISHING_DIR)).toEqual(ids);
    expect(fs.readdirSync(DEFAULT_PUBLISHING_DIR).sort()).toEqual(ids.map((id) => `${id}.json`).sort());
  });

  it.each(FR_041)('%s has the values of FR-041',
    (id, width, height, aspectRatio, frameRate, codec, audioBitRate, targetLufs, truePeakDbtp, maxDurationMs) => {
      expect(shipped(id)).toEqual({
        schemaVersion: 1, id, destination: expect.stringMatching(/./) as unknown,
        output: { size: { width, height }, frameRate, codec }, aspectRatio, audioBitRate, targetLufs, truePeakDbtp,
        maxDurationMs, source: expect.anything() as unknown,
      });
    });

  it.each(FR_041)('the shape of %s is that of its size', (id) => {
    const { aspectRatio, output: { size } } = shipped(id);
    const [across = 0, down = 0] = aspectRatio.split(':').map(Number);
    expect(size.width * down).toBe(size.height * across);
  });

  it('hold no name of a folder below plugins/ (FR-070)', () => {
    const folders = fs.readdirSync(PLUGINS_DIR, { withFileTypes: true })
      .filter((entry) => entry.isDirectory()).map(({ name }) => name.toLowerCase());
    const namesIn = (text: string): readonly string[] => folders.filter((name) => text.toLowerCase().includes(name));

    expect(folders.length).toBeGreaterThan(1);
    for (const file of fs.readdirSync(DEFAULT_PUBLISHING_DIR)) {
      const text = fs.readFileSync(path.join(DEFAULT_PUBLISHING_DIR, file), 'utf8');
      expect(namesIn(`${file}\n${text}`), file).toEqual([]);
      // The control: a planted name is found, in capitals too.
      for (const folder of folders) {
        const planted = text.replace('"destination": "', `"destination": "${folder.toUpperCase()} `);
        expect(namesIn(planted), file).toContain(folder);
      }
    }
  });
});

describe('presetIds and readPreset (FR-040)', () => {
  const temp = useTempDir('krate-demo-p22-presets-');
  const write = (name: string, content: string | Uint8Array): void => {
    fs.writeFileSync(path.join(temp.path, name), content);
  };
  /** Reads `PRESET` with `members` laid over it; an undefined one is left out. */
  const readWith = (members: Readonly<Record<string, unknown>>) => {
    write('example-site.json', JSON.stringify({ ...PRESET, ...members }));
    return readPreset(temp.path, 'example-site');
  };
  const refused = (pointer: string, message: unknown) =>
    ({ ok: false, file: 'publishing/example-site.json', pointer, message });

  it('the IDs are the <id>.json files, in ordinal order', () => {
    for (const name of ['web.json', 'b10.json', 'b2.json', 'b-1.json', 'README.md', 'web.json.bak', '.json']) write(name, '');
    fs.mkdirSync(path.join(temp.path, 'folder.json'));
    expect(presetIds(temp.path)).toEqual(['b-1', 'b10', 'b2', 'web']);
  });

  it('a good preset is read as written', () => {
    expect(readWith({})).toEqual({ ok: true, preset: PRESET });
  });

  it('refuses text that is not JSON, bytes that are not UTF-8 and JSON that is no object', () => {
    const notJson = refused('', expect.stringMatching(/^not UTF-8 JSON: .+$/));
    for (const content of ['', '{\n  "schemaVersion": 1,\n  nonsense\n}\n',
      Buffer.from(JSON.stringify({ ...PRESET, destination: 'Caf\u00e9' }), 'latin1')]) {
      write('example-site.json', content);
      expect(readPreset(temp.path, 'example-site')).toEqual(notJson);
    }
    write('example-site.json', '[]');
    expect(readPreset(temp.path, 'example-site')).toEqual(refused('', 'not a JSON object'));
  });

  it('judges the version before the schema', () => {
    expect(readWith({ schemaVersion: 2, shape: 'unknown', output: undefined }))
      .toEqual(refused('/schemaVersion', 'schemaVersion 2, this build reads 1'));
    expect(readWith({ schemaVersion: undefined, shape: 'unknown' }))
      .toEqual(refused('/schemaVersion', 'schemaVersion missing, this build reads 1'));
  });

  it.each<[string, Readonly<Record<string, unknown>>, string, string]>([
    ['a shape that is not that of the size', { aspectRatio: '1:1' }, '/output/size',
      'must be one of 1080 x 1080 for the shape 1:1'],
    ['another audio bit rate', { audioBitRate: 192_000 }, '/audioBitRate', 'must be one of [128000,256000,384000]'],
    ['an unknown member', { crf: 20 }, '/crf', 'is not a known member'],
    ['a member that only the project has', { drawSubtitles: true }, '/drawSubtitles', 'is not a known member'],
    ['an ID that is not the name of the file', { id: 'other-site' }, '/id',
      'must be "example-site", the name of the file'],
  ])('refuses %s', (_name, members, pointer, message) => {
    expect(readWith(members)).toEqual(refused(pointer, message));
  });

  it('a preset that is not there, or whose folder is not there, is a refusal too', () => {
    expect(readPreset(temp.path, 'example-site')).toEqual(refused('', 'does not exist'));
    expect(readPreset(path.join(temp.path, 'nowhere'), 'example-site'))
      .toEqual(refused('', expect.stringMatching(/^could not be read: .+$/)));
  });

  it('an ID that is no file of the folder reaches no other path', () => {
    write('outside.json', JSON.stringify(PRESET));
    const dir = path.join(temp.path, 'publishing');
    fs.mkdirSync(dir);
    expect(readPreset(dir, '../outside'))
      .toEqual({ ok: false, file: 'publishing/../outside.json', pointer: '', message: 'does not exist' });
  });
});

describe('publishedSettings and replacedMembers (FR-044)', () => {
  it('output, loudness and true peak are the preset\'s, every other member is the project\'s', () => {
    expect(publishedSettings(PROJECT, PRESET)).toEqual({
      openingTitleMs: 1000, closingCardMs: 2000, sectionTitleMs: 0, closingLines: ['One'], drawSubtitles: false,
      voiceLevelDb: -2, pluginLevelDb: 3, loweringDb: 6, targetLufs: -16, truePeakDbtp: -2,
      output: { size: { width: 1080, height: 1920 }, frameRate: 30, codec: 'h264' },
    });
  });

  const replaced = (file: Omit<RenderConfigurationFile, 'schemaVersion'>) =>
    replacedMembers({ schemaVersion: 1, ...file }, PRESET);

  it('names each member that both set, with both values', () => {
    expect(replaced({ targetLufs: -20, output: { frameRate: 60 }, drawSubtitles: false })).toEqual([
      { member: 'targetLufs', project: '-20', preset: '-16' },
      { member: 'output.frameRate', project: '60', preset: '30' },
    ]);
    expect(replaced(PROJECT)).toEqual([
      { member: 'targetLufs', project: '-20', preset: '-16' },
      { member: 'truePeakDbtp', project: '-3', preset: '-2' },
      { member: 'output.size', project: '2560 x 1440', preset: '1080 x 1920' },
      { member: 'output.frameRate', project: '60', preset: '30' },
      { member: 'output.codec', project: 'hevc', preset: 'h264' },
    ]);
  });

  it('names them also when both values are equal', () => {
    expect(replaced({ targetLufs: -16, output: { frameRate: 30 } })).toEqual([
      { member: 'targetLufs', project: '-16', preset: '-16' },
      { member: 'output.frameRate', project: '30', preset: '30' },
    ]);
  });

  it('names nothing when the file sets none of them', () => {
    expect(replaced({})).toEqual([]);
    expect(replaced({ openingTitleMs: 0, closingLines: ['One'], drawSubtitles: false, loweringDb: 6, output: {} }))
      .toEqual([]);
  });
});

describe('publishedStale (FR-048)', () => {
  const KINDS = ['published-assembly', 'published-subtitles', 'published-thumbnail', 'published-video'] as const;
  const stale = (kinds: readonly string[], reason: string) => kinds.map((kind) => ({ kind, key: 'example-site', reason }));

  /** An assembly of the contract's fixtures, with the settings and the audio bit rate that it records. */
  const recorded = (): { assembly: RecordedAssembly; settings: EffectiveSettings; audioBitRate: number } => {
    const file = path.join(PACKAGE_DIR, 'contracts', 'assembly', 'fixtures', 'valid', 'assembly-full.json');
    const assembly = readAssembly(fs.readFileSync(file, 'utf8'));
    if (assembly.kind !== 'readable') throw new Error(`assembly-full.json is ${assembly.kind}`);
    return { assembly, settings: assembly.assembly.settings, audioBitRate: assembly.assembly.format.audioBitRate };
  };

  it('unchanged settings give nothing, and neither does an assembly that is not there', () => {
    const { assembly, settings, audioBitRate } = recorded();
    expect(publishedStale('example-site', assembly, settings, audioBitRate)).toEqual([]);
    expect(publishedStale('example-site', { kind: 'none' }, settings, audioBitRate)).toEqual([]);
  });

  it('a changed size, loudness or audio bit rate makes all four stale and is named', () => {
    const { assembly, settings, audioBitRate } = recorded();
    const resized = { ...settings, output: { ...settings.output, size: { width: 1080, height: 1080 } } };
    expect(publishedStale('example-site', assembly, resized, audioBitRate)).toEqual(stale(KINDS, 'setting changed: output'));
    expect(publishedStale('example-site', assembly, { ...settings, targetLufs: settings.targetLufs - 1 }, audioBitRate))
      .toEqual(stale(KINDS, 'setting changed: targetLufs'));
    expect(publishedStale('example-site', assembly, settings, audioBitRate / 2))
      .toEqual(stale(KINDS, 'setting changed: audioBitRate'));
  });

  it('several changed settings are named in one reason, those of the project too', () => {
    const { assembly, settings, audioBitRate } = recorded();
    const now = { ...settings, drawSubtitles: !settings.drawSubtitles, targetLufs: settings.targetLufs - 1 };
    expect(publishedStale('example-site', assembly, now, audioBitRate / 2))
      .toEqual(stale(KINDS, 'setting changed: drawSubtitles, targetLufs, audioBitRate'));
  });

  it('an assembly of another version or an unreadable one makes the other three stale', () => {
    const { settings, audioBitRate } = recorded();
    const others = KINDS.slice(1);
    expect(publishedStale('example-site', { kind: 'other_version', found: '2' }, settings, audioBitRate))
      .toEqual(stale(others, 'the recorded assembly has schemaVersion 2, this build reads 1'));
    expect(publishedStale('example-site', { kind: 'unreadable', message: 'not a JSON object' }, settings, audioBitRate))
      .toEqual(stale(others, 'the recorded assembly cannot be read: not a JSON object'));
  });
});
