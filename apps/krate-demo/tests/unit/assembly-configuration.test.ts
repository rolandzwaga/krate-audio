// The render configuration (specs/krate-demo-phase15/tasks.md T020; plan section 3.2): `readRenderConfiguration`,
// `effectiveSettings`, `changedSettings` and `staleArtifacts` (FR-058, FR-062, FR-069, FR-071, DS10).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import {
  changedSettings, effectiveSettings, readRenderConfiguration, RENDER_CONFIGURATION_FILE, staleArtifacts,
} from '../../src/assembly/configuration.ts';
import type { RenderConfigurationFile } from '../../src/assembly/configuration.ts';
import type { EffectiveSettings, RecordedAssembly } from '../../src/assembly/index.ts';
import { readAssembly } from '../../src/assembly/schemas.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const FIXTURES = path.join(import.meta.dirname, '..', '..', 'contracts', 'assembly', 'fixtures');
const PLUGIN = { name: 'Example Synth', vendor: 'Example Vendor' };

const DEFAULTS: EffectiveSettings = {
  openingTitleMs: 3000,
  closingCardMs: 4000,
  sectionTitleMs: 4000,
  closingLines: ['Example Synth', 'Example Vendor'],
  drawSubtitles: true,
  voiceLevelDb: 0,
  pluginLevelDb: 0,
  loweringDb: 12,
  targetLufs: -14,
  truePeakDbtp: -1,
  output: { size: { width: 1920, height: 1080 }, frameRate: 60, codec: 'h264' },
};

const configurationFixtures = (kind: 'valid' | 'invalid'): readonly string[] =>
  fs.readdirSync(path.join(FIXTURES, kind)).filter((name) => name.startsWith('configuration-'));

/** The member at fault, by fixture. An unknown member is named itself, not the object that holds it. */
const POINTERS: Readonly<Record<string, string>> = {
  'configuration-audio-bit-rate-member.json': '/audioBitRate',
  'configuration-closing-card-above.json': '/closingCardMs',
  'configuration-closing-card-below.json': '/closingCardMs',
  'configuration-closing-line-81-characters.json': '/closingLines/0',
  'configuration-closing-line-control-characters.json': '/closingLines/1',
  'configuration-closing-line-empty.json': '/closingLines/0',
  'configuration-crf-member.json': '/crf',
  'configuration-draw-subtitles-string.json': '/drawSubtitles',
  'configuration-extra-member.json': '/pauseMs',
  'configuration-five-closing-lines.json': '/closingLines',
  'configuration-lowering-above.json': '/loweringDb',
  'configuration-lowering-below.json': '/loweringDb',
  'configuration-missing-schemaVersion.json': '/schemaVersion',
  'configuration-no-closing-lines.json': '/closingLines',
  'configuration-opening-title-above.json': '/openingTitleMs',
  'configuration-opening-title-below.json': '/openingTitleMs',
  'configuration-opening-title-fraction.json': '/openingTitleMs',
  'configuration-output-codec-av1.json': '/output/codec',
  'configuration-output-extra-member.json': '/output/encoder',
  'configuration-output-frame-rate-50.json': '/output/frameRate',
  'configuration-output-size-1280x1024.json': '/output/size',
  'configuration-output-size-extra-member.json': '/output/size',
  'configuration-plugin-level-above.json': '/pluginLevelDb',
  'configuration-plugin-level-below.json': '/pluginLevelDb',
  'configuration-schema-version-2.json': '/schemaVersion',
  'configuration-section-title-1.json': '/sectionTitleMs',
  'configuration-section-title-above.json': '/sectionTitleMs',
  'configuration-section-title-below.json': '/sectionTitleMs',
  'configuration-target-above.json': '/targetLufs',
  'configuration-target-below.json': '/targetLufs',
  'configuration-true-peak-above.json': '/truePeakDbtp',
  'configuration-true-peak-below.json': '/truePeakDbtp',
  'configuration-voice-level-above.json': '/voiceLevelDb',
  'configuration-voice-level-below.json': '/voiceLevelDb',
};

describe('readRenderConfiguration', () => {
  const temp = useTempDir('krate-demo-p15-configuration-');
  const read = (content: string | Uint8Array): ReturnType<typeof readRenderConfiguration> => {
    fs.writeFileSync(path.join(temp.path, RENDER_CONFIGURATION_FILE), content);
    return readRenderConfiguration(temp.path);
  };

  it('a missing file gives every default (DS10)', async () => {
    expect(await readRenderConfiguration(temp.path)).toEqual({ ok: true, configuration: { schemaVersion: 1 } });
    expect(effectiveSettings({ schemaVersion: 1 }, PLUGIN)).toEqual(DEFAULTS);
  });

  it.each(configurationFixtures('valid'))('%s is read as written', async (name) => {
    const text = fs.readFileSync(path.join(FIXTURES, 'valid', name), 'utf8');
    expect(await read(text)).toEqual({ ok: true, configuration: JSON.parse(text) as unknown });
  });

  it('every invalid fixture has its pointer in the table', () => {
    expect(Object.keys(POINTERS).sort()).toEqual([...configurationFixtures('invalid')].sort());
  });

  it.each(Object.entries(POINTERS))('%s is refused at %s', async (name, pointer) => {
    const result = await read(fs.readFileSync(path.join(FIXTURES, 'invalid', name)));
    expect(result).toEqual({ ok: false, pointer, message: expect.stringMatching(/^.+$/) as unknown });
  });

  it('a wrong section title length gives both of its rules in one message', async () => {
    expect(await read('{ "schemaVersion": 1, "sectionTitleMs": 999 }'))
      .toEqual({ ok: false, pointer: '/sectionTitleMs', message: 'must be 0 or must be >= 1000' });
  });

  it('the version is read before the schema and named with the supported one', async () => {
    expect(await read('{ "schemaVersion": 2, "crf": 20 }'))
      .toEqual({ ok: false, pointer: '/schemaVersion', message: 'schemaVersion 2, this build reads 1' });
    expect(await read('{ "crf": 20 }'))
      .toEqual({ ok: false, pointer: '/schemaVersion', message: 'schemaVersion missing, this build reads 1' });
  });

  it('refuses text that is not JSON, bytes that are not UTF-8 and JSON that is no object', async () => {
    const notJson = { ok: false, pointer: '', message: expect.stringMatching(/^not UTF-8 JSON: .+$/) as unknown };
    expect(await read('{\n  "schemaVersion": 1,\n  nonsense\n}\n')).toEqual(notJson);
    expect(await read('')).toEqual(notJson);
    // Valid JSON, but for one Latin-1 byte.
    expect(await read(Buffer.from('{ "schemaVersion": 1, "closingLines": ["Caf\u00e9"] }', 'latin1'))).toEqual(notJson);
    for (const text of ['[]', 'null', '1']) {
      expect(await read(text)).toEqual({ ok: false, pointer: '', message: 'not a JSON object' });
    }
  });

  it('a path that exists and cannot be read is not a missing file', async () => {
    fs.mkdirSync(path.join(temp.path, RENDER_CONFIGURATION_FILE));
    expect(await readRenderConfiguration(temp.path))
      .toEqual({ ok: false, pointer: '', message: expect.stringMatching(/^could not be read: .+$/) as unknown });
  });
});

describe('effectiveSettings', () => {
  const settings = (file: Omit<RenderConfigurationFile, 'schemaVersion'>, plugin = PLUGIN): EffectiveSettings =>
    effectiveSettings({ schemaVersion: 1, ...file }, plugin);

  it('takes every configured value, 0 and false included', () => {
    const configured: EffectiveSettings = {
      openingTitleMs: 0, closingCardMs: 1, sectionTitleMs: 0, closingLines: ['One'], drawSubtitles: false,
      voiceLevelDb: -2, pluginLevelDb: 3, loweringDb: 0, targetLufs: -20, truePeakDbtp: -2,
      output: { size: { width: 1280, height: 720 }, frameRate: 30, codec: 'hevc' },
    };
    expect(settings(configured)).toEqual(configured);
  });

  it('fills output member by member', () => {
    const { output } = DEFAULTS;
    expect(settings({ output: {} }).output).toEqual(output);
    expect(settings({ output: { codec: 'hevc' } }).output).toEqual({ ...output, codec: 'hevc' });
    expect(settings({ output: { frameRate: 30 } }).output).toEqual({ ...output, frameRate: 30 });
    expect(settings({ output: { size: { width: 2560, height: 1440 } } }).output)
      .toEqual({ ...output, size: { width: 2560, height: 1440 } });
  });

  it('cleans the closing lines, configured or default', () => {
    expect(settings({ closingLines: ['  Out\tnow ', 'Made by\nExample Audio', 'a\u0007b'] }).closingLines)
      .toEqual(['Out now', 'Made by Example Audio', 'ab']);
    expect(settings({}, { name: ' Example\nSynth', vendor: 'Example  Vendor' }).closingLines)
      .toEqual(['Example Synth', 'Example Vendor']);
  });

  it('leaves out a name or vendor that is empty after cleaning', () => {
    expect(settings({}, { name: 'Example Synth', vendor: '' }).closingLines).toEqual(['Example Synth']);
    expect(settings({}, { name: 'Example Synth', vendor: ' \t\u0001' }).closingLines).toEqual(['Example Synth']);
    expect(settings({}, { name: '', vendor: '' }).closingLines).toEqual([]);
  });
});

describe('changedSettings', () => {
  const changes: EffectiveSettings = {
    openingTitleMs: 3001, closingCardMs: 0, sectionTitleMs: 0, closingLines: ['Example Vendor', 'Example Synth'],
    drawSubtitles: false, voiceLevelDb: 0.5, pluginLevelDb: -1, loweringDb: 0, targetLufs: -16, truePeakDbtp: -1.5,
    output: { ...DEFAULTS.output, codec: 'hevc' },
  };

  it.each(Object.entries(changes))('a changed %s is named alone', (member, value) => {
    expect(changedSettings(DEFAULTS, { ...DEFAULTS, [member]: value as unknown })).toEqual([member]);
  });

  it('names output once, whichever and however many of its members changed', () => {
    const outputs: readonly EffectiveSettings['output'][] = [
      { ...DEFAULTS.output, size: { width: 1280, height: 720 } },
      { ...DEFAULTS.output, frameRate: 30 },
      { size: { width: 2560, height: 1440 }, frameRate: 30, codec: 'hevc' },
    ];
    for (const output of outputs) expect(changedSettings(DEFAULTS, { ...DEFAULTS, output })).toEqual(['output']);
  });

  it('names several members in the order of the settings', () => {
    expect(changedSettings(DEFAULTS, { ...DEFAULTS, closingLines: [], openingTitleMs: 0 }))
      .toEqual(['openingTitleMs', 'closingLines']);
  });

  it('a file that repeats the defaults changes nothing, in any member order', () => {
    const repeated = effectiveSettings({
      output: { codec: 'h264', frameRate: 60, size: { height: 1080, width: 1920 } },
      truePeakDbtp: -1, targetLufs: -14, loweringDb: 12, pluginLevelDb: 0, voiceLevelDb: 0, drawSubtitles: true,
      closingLines: ['Example Synth', 'Example Vendor'], sectionTitleMs: 4000, closingCardMs: 4000, openingTitleMs: 3000,
      schemaVersion: 1,
    }, PLUGIN);
    expect(changedSettings(DEFAULTS, repeated)).toEqual([]);
    expect(changedSettings(repeated, DEFAULTS)).toEqual([]);
  });
});

describe('staleArtifacts', () => {
  const recorded = (): { readonly assembly: RecordedAssembly; readonly settings: EffectiveSettings } => {
    const assembly = readAssembly(fs.readFileSync(path.join(FIXTURES, 'valid', 'assembly-full.json'), 'utf8'));
    if (assembly.kind !== 'readable') throw new Error(`assembly-full.json is ${assembly.kind}`);
    return { assembly, settings: assembly.assembly.settings };
  };

  it('no recorded assembly and unchanged settings give nothing', () => {
    const { assembly, settings } = recorded();
    expect(staleArtifacts({ kind: 'none' }, settings)).toEqual([]);
    expect(staleArtifacts(assembly, settings)).toEqual([]);
  });

  it('changed closing lines give the assembly and the video', () => {
    const { assembly, settings } = recorded();
    const reason = 'setting changed: closingLines';
    expect(staleArtifacts(assembly, { ...settings, closingLines: ['Another line'] }))
      .toEqual([{ kind: 'assembly-config', reason }, { kind: 'final-video', reason }]);
  });

  it('a changed drawSubtitles leaves the SRT file current', () => {
    const { assembly, settings } = recorded();
    expect(staleArtifacts(assembly, { ...settings, drawSubtitles: !settings.drawSubtitles }).map(({ kind }) => kind))
      .toEqual(['assembly-config', 'final-video']);
  });

  it('a changed opening title gives the subtitles too, whose reason names only that setting', () => {
    const { assembly, settings } = recorded();
    const reason = 'setting changed: openingTitleMs, closingLines';
    expect(staleArtifacts(assembly,
      { ...settings, openingTitleMs: settings.openingTitleMs + 1, closingLines: ['Another line'] })).toEqual([
      { kind: 'subtitles', reason: 'setting changed: openingTitleMs' },
      { kind: 'assembly-config', reason },
      { kind: 'final-video', reason },
    ]);
  });

  it.each<[RecordedAssembly, string]>([
    [{ kind: 'other_version', found: '2' }, 'the recorded assembly has schemaVersion 2, this build reads 1'],
    [{ kind: 'unreadable', message: 'not JSON: oops' }, 'the recorded assembly cannot be read: not JSON: oops'],
  ])('%o gives the assembly and the video with the reason', (assembly, reason) => {
    expect(staleArtifacts(assembly, DEFAULTS))
      .toEqual([{ kind: 'assembly-config', reason }, { kind: 'final-video', reason }]);
  });
});
