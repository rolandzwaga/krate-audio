// SC-019 and the schema's half of SC-036 (specs/krate-demo-phase22/tasks.md T011; FR-050, FR-059, FR-064): the default
// export and the preview write the texts that the code of the phase base wrote, byte for byte, and
// `render-configuration.json` got no new member. The texts are in tests/fixtures/assembly/default-export/; its README.md
// names the commit.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import type { Assembly } from '../../src/assembly/index.ts';
import { assemblyText } from '../../src/assembly/schemas.ts';
import type { Draft } from '../helpers/assembly-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { DEFAULT_EXPORT_PROJECTS, HASH_WORD, TEXT_FILES, textsOf } from '../fixtures/assembly/default-export/projects.ts';
import type { ExportTexts, TextFile } from '../fixtures/assembly/default-export/projects.ts';

const temp = useTempDir('krate-demo-p22-default-export-');

const FIXTURES = fileURLToPath(new URL('../fixtures/assembly/default-export/', import.meta.url));
const SCHEMA = 'render-configuration.schema.json';
const FILES = Object.keys(TEXT_FILES) as readonly TextFile[];

function storedTexts(name: string): ExportTexts {
  const read = (file: TextFile): string => fs.readFileSync(path.join(FIXTURES, name, file), 'utf8');
  return { 'assembly.json': read('assembly.json'), 'preview-assembly.json': read('preview-assembly.json'),
    'subtitles.srt': read('subtitles.srt') };
}

/** The files whose bytes are others than the stored ones. */
function changedFiles(name: string, texts: ExportTexts): readonly TextFile[] {
  const stored = storedTexts(name);
  return FILES.filter((file) => !Buffer.from(texts[file]).equals(Buffer.from(stored[file])));
}

describe('SC-019: the default export and the preview are unchanged', () => {
  it.each(DEFAULT_EXPORT_PROJECTS)('$name', async (entry) => {
    const texts = await textsOf(entry, temp.path);
    expect(texts).toEqual(storedTexts(entry.name)); // shows the difference
    expect(changedFiles(entry.name, texts)).toEqual([]);
  });

  it('the projects show what they are for', () => {
    const assemblyOf = (name: string): Assembly => JSON.parse(storedTexts(name)['assembly.json']) as Assembly;
    const placementOf = (name: string): unknown => assemblyOf(name).pieces.flatMap((p) => (p.kind === 'card' ? [] : [p.placement]))[0];
    // 760 rows fit the 900 of the picture area once, 1035 only reduced.
    expect(placementOf('narrow-editor')).toEqual({ x: 750, y: 160, width: 420, height: 760 });
    expect(placementOf('tall-editor')).toEqual({ x: 612, y: 90, width: 696, height: 900 });
    expect(assemblyOf('two-line-title').texts.find((t) => t.role === 'section_title')?.lines).toHaveLength(2);
    expect(assemblyOf('several-cues').cues.length).toBeGreaterThan(2);
    expect(assemblyOf('canvas-1280x720').format).toMatchObject({ width: 1280, height: 720 });
    expect(assemblyOf('canvas-2560x1440').format).toMatchObject({ width: 2560, height: 1440 });
    for (const { name } of DEFAULT_EXPORT_PROJECTS) {
      expect(assemblyOf(name).files.map((f) => f.sha256).filter((hash) => hash !== HASH_WORD), name).toEqual([]);
    }
  });

  it('planted changes: a placement moved by 2 px, and the text of one cue', () => {
    const name = 'several-cues';
    const stored = storedTexts(name);
    const edited = (change: (assembly: Draft<Assembly>) => void): ExportTexts => {
      const assembly = JSON.parse(stored['assembly.json']) as Draft<Assembly>;
      change(assembly);
      return { ...stored, 'assembly.json': assemblyText(assembly) };
    };
    expect(changedFiles(name, edited(() => undefined))).toEqual([]);

    expect(changedFiles(name, edited(({ pieces }) => {
      const piece = pieces.find((p) => p.kind === 'run');
      if (piece === undefined) throw new Error('no run');
      piece.placement.x += 2;
    }))).toEqual(['assembly.json']);

    expect(changedFiles(name, edited(({ cues }) => {
      const cue = cues[1];
      if (cue === undefined) throw new Error('no second cue');
      cue.lines[0] = `${cue.lines[0] ?? ''}.`;
    }))).toEqual(['assembly.json']);
    const srt = stored['subtitles.srt'].replace('plain oscillator', 'plain  oscillator');
    expect(srt).not.toBe(stored['subtitles.srt']);
    expect(changedFiles(name, { ...stored, 'subtitles.srt': srt })).toEqual(['subtitles.srt']);
  });
});

describe('SC-036: no new setting', () => {
  it('render-configuration.schema.json', () => {
    const now = fs.readFileSync(fileURLToPath(new URL(`../../contracts/assembly/${SCHEMA}`, import.meta.url)));
    expect(now.equals(fs.readFileSync(path.join(FIXTURES, SCHEMA)))).toBe(true);
  });
});
