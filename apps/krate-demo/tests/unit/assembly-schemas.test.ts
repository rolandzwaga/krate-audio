// The assembly's reader and writer (specs/krate-demo-phase15/tasks.md T020; plan section 3.6): `readAssembly`,
// `requireAssembly` and `assemblyText` (FR-021, FR-071). The problem of a publishing preset: Phase 22, T022 (FR-042); of
// the measured areas: Phase 23, T030 (plan section 4.2).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { AssemblyError } from '../../src/assembly/errors.ts';
import type { Assembly } from '../../src/assembly/index.ts';
import { assemblyText, elementAreasProblem, publishingPresetProblem, readAssembly, requireAssembly }
  from '../../src/assembly/schemas.ts';
import { ASSEMBLY_PATH, writeAssemblyFolder } from '../helpers/assembly-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const FIXTURES = path.join(import.meta.dirname, '..', '..', 'contracts', 'assembly', 'fixtures');
const fixtures = (kind: 'valid' | 'invalid'): readonly string[] =>
  fs.readdirSync(path.join(FIXTURES, kind)).filter((name) => name.startsWith('assembly-'));
const fixture = (kind: 'valid' | 'invalid', name: string): string =>
  fs.readFileSync(path.join(FIXTURES, kind, name), 'utf8');

/** The version found, by fixture. The schema refuses every other invalid fixture. */
const VERSION_FIXTURES: Readonly<Record<string, string>> = {
  'assembly-missing-schemaVersion.json': 'missing',
  'assembly-schema-version-2.json': '2',
};
const SCHEMA_FIXTURES = fixtures('invalid').filter((name) => !Object.hasOwn(VERSION_FIXTURES, name));

/** What `requireAssembly` throws for `text`. */
function refusal(text: string): AssemblyError {
  try {
    requireAssembly(text);
  } catch (error) {
    if (error instanceof AssemblyError) return error;
    throw error;
  }
  throw new Error('requireAssembly accepted the text');
}

describe('readAssembly', () => {
  const temp = useTempDir('krate-demo-p15-schemas-');

  it.each(fixtures('valid'))('%s is readable', (name) => {
    const text = fixture('valid', name);
    expect(readAssembly(text)).toEqual({ kind: 'readable', assembly: JSON.parse(text) as unknown });
  });

  it('the hand-made assembly folder is readable', () => {
    const { projectDir, assembly } = writeAssemblyFolder(temp.path);
    const text = fs.readFileSync(path.join(projectDir, ASSEMBLY_PATH), 'utf8');
    expect(readAssembly(text)).toEqual({ kind: 'readable', assembly });
  });

  it.each(Object.entries(VERSION_FIXTURES))('%s is another version, found: %s', (name, found) => {
    expect(readAssembly(fixture('invalid', name))).toEqual({ kind: 'other_version', found });
  });

  it('the version is read before any other member', () => {
    expect(readAssembly('{ "schemaVersion": 7, "shape": "unknown" }')).toEqual({ kind: 'other_version', found: '7' });
    expect(readAssembly('{ "schemaVersion": "1" }')).toEqual({ kind: 'other_version', found: '"1"' });
  });

  it.each(SCHEMA_FIXTURES)('%s is unreadable, with one line that starts with a pointer', (name) => {
    expect(readAssembly(fixture('invalid', name)))
      .toEqual({ kind: 'unreadable', message: expect.stringMatching(/^\/\S* .+$/) as unknown });
  });

  it('text that is not JSON gives one line, also when the parser quotes several', () => {
    for (const text of ['', '{\n"schemaVersion": 1,\nnonsense\n}', '\n\noops\n\n']) {
      expect(readAssembly(text)).toEqual({ kind: 'unreadable', message: expect.stringMatching(/^not JSON: .+$/) as unknown });
    }
  });

  it('JSON that is no object is unreadable', () => {
    for (const text of ['[]', 'null', '"assembly"']) {
      expect(readAssembly(text)).toEqual({ kind: 'unreadable', message: 'not a JSON object' });
    }
  });
});

describe('requireAssembly', () => {
  it('returns a valid assembly', () => {
    const text = fixture('valid', 'assembly-full.json');
    expect(requireAssembly(text)).toEqual(JSON.parse(text));
  });

  it('another version is assembly_version, with both versions', () => {
    const error = refusal(fixture('invalid', 'assembly-schema-version-2.json'));
    expect(error.code).toBe('assembly_version');
    expect(error.message).toBe('the assembly has schemaVersion 2, this build reads 1');
  });

  it.each([
    ['assembly-settings-lowering-above.json', '/settings/loweringDb must be <= 40'],
    ['assembly-chapter-title-line-break.json', '/chapters/1/title must match pattern'],
    ['assembly-extra-member.json', '/createdAt is not a known member'],
    ['assembly-run-missing-placement.json', '/pieces/1 '],
    ['assembly-missing-settings.json', '/ must have required property \'settings\''],
  ])('%s is assembly_invalid: %s', (name, problem) => {
    const error = refusal(fixture('invalid', name));
    expect(error.code).toBe('assembly_invalid');
    expect(error.message).toContain(`the assembly cannot be read: ${problem}`);
  });

  it('text that is not JSON is assembly_invalid', () => {
    expect(refusal('oops').code).toBe('assembly_invalid');
  });
});

describe('assemblyText', () => {
  it('is canonical: one line, members sorted, whatever their order in the object', () => {
    const assembly = requireAssembly(fixture('valid', 'assembly-full.json'));
    const reversed = Object.fromEntries(Object.entries(assembly).reverse()) as unknown as Assembly;
    const text = assemblyText(assembly);
    expect(assemblyText(reversed)).toBe(text);
    expect(text.startsWith('{"audio":{"gainCurve":[')).toBe(true);
    expect(text).not.toContain('\n');
  });

  it.each(fixtures('valid'))('%s comes back equal', (name) => {
    const assembly = requireAssembly(fixture('valid', name));
    expect(readAssembly(assemblyText(assembly))).toEqual({ kind: 'readable', assembly });
  });
});

describe('publishingPresetProblem', () => {
  const PUBLISHING = path.join(import.meta.dirname, '..', '..', 'publishing');
  const preset = (): Record<string, unknown> =>
    JSON.parse(fs.readFileSync(path.join(PUBLISHING, 'youtube.json'), 'utf8')) as Record<string, unknown>;
  const output = (width: number, height: number) => ({ size: { width, height }, frameRate: 60, codec: 'h264' });

  it.each(fs.readdirSync(PUBLISHING))('%s has none', (name) => {
    expect(publishingPresetProblem(JSON.parse(fs.readFileSync(path.join(PUBLISHING, name), 'utf8')))).toBeNull();
  });

  it.each([
    ['16:9', 1080, 1920, '1280 x 720, 1920 x 1080, 2560 x 1440'],
    ['9:16', 1920, 1080, '1080 x 1920'],
    ['1:1', 1080, 1350, '1080 x 1080'],
  ])('shape %s with %i x %i: the message names the shape and its sizes', (aspectRatio, width, height, sizes) => {
    expect(publishingPresetProblem({ ...preset(), aspectRatio, output: output(width, height) }))
      .toEqual({ pointer: '/output/size', message: `must be one of ${sizes} for the shape ${aspectRatio}` });
  });

  it.each<[string, Record<string, unknown>, string, string]>([
    ['an unknown shape', { aspectRatio: '4:5' }, '/aspectRatio', 'must be "16:9" or must be "9:16" or must be "1:1"'],
    ['no shape', { aspectRatio: undefined }, '', "must have required property 'aspectRatio'"],
    ['an output that is no object', { output: '1080p' }, '/output', 'must be object'],
    ['an output without a size', { output: { frameRate: 60, codec: 'h264' } }, '/output', "must have required property 'size'"],
    ['a member that only the project has', { drawSubtitles: true }, '/drawSubtitles', 'is not a known member'],
    ['another audio bit rate', { audioBitRate: 192_000 }, '/audioBitRate', 'must be one of [128000,256000,384000]'],
  ])('%s', (_name, members, pointer, message) => {
    const value: unknown = JSON.parse(JSON.stringify({ ...preset(), ...members }));
    expect(publishingPresetProblem(value)).toEqual({ pointer, message });
  });

  it('the version is read before any other member', () => {
    expect(publishingPresetProblem({ schemaVersion: 2, shape: 'unknown' }))
      .toEqual({ pointer: '/schemaVersion', message: 'schemaVersion 2, this build reads 1' });
    expect(publishingPresetProblem([])).toEqual({ pointer: '', message: 'not a JSON object' });
  });
});

describe('elementAreasProblem', () => {
  const read = (kind: 'valid' | 'invalid', name: string): unknown => JSON.parse(fixture(kind, `element-areas-${name}.json`));

  it.each(['one', 'sixteen'])('%s: none', (name) => {
    expect(elementAreasProblem(read('valid', name))).toBeNull();
  });

  it.each([
    ['no-areas', '/areas', 'must NOT have fewer than 1 items'],
    ['17-areas', '/areas', 'must NOT have more than 16 items'],
    ['width-7', '/areas/0/width', 'must be >= 8'],
    ['height-7', '/areas/0/height', 'must be >= 8'],
    ['after-action-negative', '/areas/0/afterAction', 'must be >= 0'],
    ['area-missing-after-action', '/areas/0', "must have required property 'afterAction'"],
    ['missing-recording', '', "must have required property 'recording'"],
    ['extra-member', '/measuredAt', 'is not a known member'],
    ['recording-extra-member', '/recording/path', 'is not a known member'],
    ['area-extra-member', '/areas/0/shotIndex', 'is not a known member'],
  ])('%s: %s %s', (name, pointer, message) => {
    expect(elementAreasProblem(read('invalid', name))).toEqual({ pointer, message });
  });

  it('the version is read before any other member', () => {
    expect(elementAreasProblem({ schemaVersion: 2, shape: 'unknown' }))
      .toEqual({ pointer: '/schemaVersion', message: 'schemaVersion 2, this build reads 1' });
    expect(elementAreasProblem(null)).toEqual({ pointer: '', message: 'not a JSON object' });
  });
});
