// SC-010 (specs/krate-demo-phase23/tasks.md T010; FR-058): without an active shot and without a template, the assembly, the
// subtitles, the manifest and the texts that FFmpeg gets are those of the phase base, byte for byte. The texts are in
// tests/fixtures/assembly/phase23-base/; its README.md names the commit.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import type { Assembly, EffectiveSettings, ThumbnailPlan } from '../../src/assembly/index.ts';
import type { Manifest } from '../../src/project/manifest.ts';
import { HASH_WORD } from '../fixtures/assembly/default-export/projects.ts';
import {
  BASE_PROJECTS, baseTextsOf, comparableManifest, expectedFiles, PLACE_WORD, runsOf, SIZE_WORD, TIME_WORD,
} from '../fixtures/assembly/phase23-base/projects.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p23-unchanged-');

const FIXTURES = fileURLToPath(new URL('../fixtures/assembly/phase23-base/', import.meta.url));
const ALL_FILES = BASE_PROJECTS.flatMap(expectedFiles);
type Texts = ReadonlyMap<string, string>;

const stored = (file: string): string => fs.readFileSync(path.join(FIXTURES, ...file.split('/')), 'utf8');
const storedTexts = (files: readonly string[]): Texts => new Map(files.map((file) => [file, stored(file)]));

/** `<file>:<line>` of the first difference of each file that is not the same in both. */
function differences(base: Texts, now: Texts): readonly string[] {
  return [...new Set([...base.keys(), ...now.keys()])].flatMap((file) => {
    if (base.get(file) === now.get(file)) return [];
    const before = base.get(file)?.split('\n') ?? [];
    const after = now.get(file)?.split('\n') ?? [];
    const lines = Array.from({ length: Math.max(before.length, after.length) }, (_, i) => i);
    return [`${file}:${String(lines.findIndex((i) => before[i] !== after[i]) + 1)}`];
  });
}

describe('SC-010: the output without shots is that of the phase base', () => {
  it.each(BASE_PROJECTS)('$name', async (entry) => {
    const base = storedTexts(expectedFiles(entry));
    const now = await baseTextsOf(entry, temp.path);
    expect(differences(base, now)).toEqual([]);
    expect(now).toEqual(base);
  });

  it('the folder has these texts and no other', () => {
    const found = fs.readdirSync(FIXTURES, { recursive: true, withFileTypes: true }).filter((entry) => entry.isFile())
      .map((entry) => path.relative(FIXTURES, path.join(entry.parentPath, entry.name)).replaceAll('\\', '/'));
    expect(found.sort()).toEqual([...ALL_FILES, 'README.md', 'projects.ts'].sort());
  });
});

describe('the projects show what they are for', () => {
  const assemblyOf = (run: string): Assembly => JSON.parse(stored(`${run}/assembly.json`)) as Assembly;

  it('a held picture and three sizes of the editor; an upright and a square canvas', () => {
    const { pieces } = assemblyOf('three-segments/instagram-reels'); // the wide canvas gives two sizes the same place
    expect(pieces.some((piece) => piece.kind === 'held')).toBe(true);
    const heights = pieces.flatMap((piece) => (piece.kind === 'card' ? [] : [piece.placement.height]));
    expect(new Set(heights).size).toBe(3);
    for (const [run, height] of [['instagram-reels', 1920], ['square-post', 1080]] as const) {
      expect(assemblyOf(`three-segments/${run}`).format, run).toMatchObject({ width: 1080, height });
      const plan = JSON.parse(stored(`three-segments/${run}/thumbnail-plan.json`)) as ThumbnailPlan;
      expect(plan.canvas, run).toEqual({ width: 1080, height });
      expect(plan.title, run).not.toBeNull();
    }
  });

  it('shots that are notes', () => {
    const shots = BASE_PROJECTS.find(({ name }) => name === 'shots-as-notes')?.shots ?? [];
    expect(shots.length).toBeGreaterThan(0);
    for (const shot of shots) expect(Object.keys(shot).sort()).toEqual(['description', 'segmentId']);
  });

  it('every setting is another than the default', () => {
    const changed = assemblyOf('all-settings/export').settings;
    const plain = assemblyOf('one-segment/export').settings;
    const members = Object.keys(plain) as (keyof EffectiveSettings)[];
    expect(members.filter((member) => JSON.stringify(changed[member]) === JSON.stringify(plain[member]))).toEqual([]);
    for (const member of ['size', 'frameRate', 'codec'] as const) {
      expect(changed.output[member], member).not.toEqual(plain.output[member]);
    }
  });

  it('words stand for what varies, and only for that', () => {
    for (const run of BASE_PROJECTS.flatMap((entry) => runsOf(entry).map((name) => `${entry.name}/${name}`))) {
      const { createdAt, plugin, artifacts } = JSON.parse(stored(`${run}/project.json`)) as Manifest;
      expect([createdAt, plugin.module], run).toEqual([TIME_WORD, PLACE_WORD]);
      expect(artifacts.filter((entry) => entry.recordedAt !== TIME_WORD), run).toEqual([]);
      const kindsWith = (test: (entry: Manifest['artifacts'][number]) => boolean): readonly string[] =>
        [...new Set(artifacts.filter(test).map((entry) => entry.kind))];
      expect(kindsWith((entry) => (entry.bytes as unknown) === SIZE_WORD), run)
        .toEqual(['plugin-metadata', 'plugin-build', 'validation-report', 'execution-log']);
      expect(kindsWith((entry) => entry.sha256 !== HASH_WORD).filter((kind) => !kind.endsWith('subtitles')), run)
        .toEqual(['demo-file', 'screen-recording']);
      expect(assemblyOf(run).files.filter(({ sha256 }) => sha256 !== HASH_WORD), run).toEqual([]);
    }
    // No folder of a machine, and only LF.
    expect(ALL_FILES.filter((file) => /[A-Za-z]:[\\/]|\r/.test(stored(file)))).toEqual([]);
  });
});

describe('a planted difference', () => {
  /** The file with the last byte of this line changed. */
  function planted(file: string, line: number): string {
    return stored(file).split('\n')
      .map((text, i) => (i === line - 1 ? `${text.slice(0, -1)}${text.endsWith('~') ? '-' : '~'}` : text)).join('\n');
  }

  it.each([
    ['one-segment/export/assembly.json', 1],
    ['three-segments/export/subtitles.srt', 3],
    ['shots-as-notes/export/project.json', 12],
    ['all-settings/preview/graph.txt', 2],
    ['three-segments/export/text.ass', 9],
    ['three-segments/instagram-reels/chapters.txt', 1],
    ['three-segments/square-post/thumbnail-plan.json', 4],
  ])('one changed byte in %s, line %i', (file, line) => {
    const base = storedTexts(ALL_FILES);
    expect(differences(base, storedTexts(ALL_FILES))).toEqual([]);
    const text = planted(file, line);
    expect(Buffer.byteLength(text)).toBe(Buffer.byteLength(stored(file)));
    expect(differences(base, new Map([...base, [file, text]]))).toEqual([`${file}:${String(line)}`]);
  });

  it('a missing file, one more file, and one line more or less', () => {
    const base = new Map([['a', 'x\ny'], ['b', 'z']]);
    expect(differences(base, new Map([['a', 'x\ny']]))).toEqual(['b:1']);
    expect(differences(base, new Map([...base, ['c', '']]))).toEqual(['c:1']);
    expect(differences(base, new Map([...base, ['a', 'x\ny\n']]))).toEqual(['a:3']);
    expect(differences(base, new Map([...base, ['a', 'x']]))).toEqual(['a:2']);
  });

  it('one more input of the assembly stays in the manifest, and another layout of the text is refused', () => {
    const text = stored('one-segment/export/project.json');
    expect(comparableManifest(text)).toBe(text);
    const manifest = JSON.parse(text) as Manifest;
    const input = { kind: 'demo-file', part: 'shots', fingerprint: 'planted', demoFileSha256: 'planted' };
    const more = `${JSON.stringify({ ...manifest, artifacts: manifest.artifacts.map((entry) =>
      (entry.kind === 'assembly-config' ? { ...entry, inputs: [...entry.inputs, input] } : entry)) }, null, 2)}\n`;
    expect(more).not.toBe(text);
    expect(comparableManifest(more)).toBe(more);
    expect(() => comparableManifest(JSON.stringify(manifest))).toThrow('two spaces');
  });
});
