// No element ID in the application's code (specs/krate-demo-phase12/spec.md FR-053, SC-023; tasks.md T064): the element
// and page IDs of the two committed presentation schemas occur nowhere in src/ or host/src/, comments stripped.
// Everything plugin-specific is data. A real hit is a defect of the file that holds it, never of this list.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { stripComments } from '../helpers/strip-comments.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const PACKAGE_DIR = fileURLToPath(new URL('../..', import.meta.url));

interface Tree {
  readonly name: string;
  readonly dir: string;
  readonly extensions: readonly string[];
}

const SRC: Tree = { name: 'src', dir: path.join(PACKAGE_DIR, 'src'), extensions: ['.ts'] };
const HOST_SRC: Tree = { name: 'host/src', dir: path.join(PACKAGE_DIR, 'host', 'src'), extensions: ['.h', '.cpp'] };

const SCHEMAS = [
  { name: 'fixture', file: path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json') },
  { name: 'Profundum', file: path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json') },
] as const;

function elementsOf(file: string): readonly { readonly id: string; readonly type: string }[] {
  return readSnapshot(file).presentation?.schema.elements ?? [];
}

const ALL_IDS = [...new Set(SCHEMAS.flatMap(({ file }) => elementsOf(file).map((element) => element.id)))];

function filesOf(tree: Tree): string[] {
  return fs
    .readdirSync(tree.dir, { recursive: true, withFileTypes: true })
    .filter((entry) => entry.isFile() && tree.extensions.includes(path.extname(entry.name)))
    .map((entry) => path.join(entry.parentPath, entry.name));
}

/** The IDs in the text of one file. A C++ digit separator (1'000) is no quote, so it goes before the comments do. */
function idsIn(file: string, text: string): string[] {
  const code = stripComments(path.extname(file) === '.ts' ? text : text.replace(/(\d)'(?=\d)/g, '$1'));
  return ALL_IDS.filter((id) => code.includes(id));
}

function sweep(tree: Tree): string[] {
  return filesOf(tree).flatMap((file) =>
    idsIn(file, fs.readFileSync(file, 'utf8')).map(
      (id) => `${path.relative(tree.dir, file).split(path.sep).join('/')}: ${id}`,
    ),
  );
}

describe('SC-023: no element ID in the application code', () => {
  it.each(SCHEMAS)('precondition: the committed $name schema has elements, pages among them', ({ file }) => {
    const elements = elementsOf(file);
    expect(elements.length).toBeGreaterThan(0);
    expect(elements.filter((element) => element.type === 'tab').length).toBeGreaterThan(0);
    expect(elements.filter((element) => element.id.trim() === '')).toEqual([]);
  });

  it.each([SRC, HOST_SRC])('$name holds none of them', (tree) => {
    expect(ALL_IDS.length).toBeGreaterThan(0);
    for (const extension of tree.extensions) {
      expect(filesOf(tree).some((file) => file.endsWith(extension)), extension).toBe(true);
    }
    expect(sweep(tree)).toEqual([]);
  });
});

describe('SC-023: the sweep finds a planted ID', () => {
  const temp = useTempDir('krate-demo-p12-ids-');

  // The C++ file has digit separators, one of them on a line with a trailing comment.
  it.each([
    { language: 'TypeScript', tree: SRC, file: 'engine/presentation.ts', declare: 'const planted =' },
    { language: 'C++', tree: HOST_SRC, file: 'presentation_methods.cpp', declare: 'constexpr auto kPlanted =' },
  ])('in a copy of one $language file, and not when it stands in a comment', ({ tree, file, declare }) => {
    const copyTree: Tree = { ...tree, dir: temp.path };
    const name = path.basename(file);
    const copy = path.join(temp.path, name);
    const original = fs.readFileSync(path.join(tree.dir, file), 'utf8');

    for (const schema of SCHEMAS) {
      const id = elementsOf(schema.file).find((element) => element.type === 'tab')?.id ?? '';
      expect(id).not.toBe('');

      const comments = `// ${id}\n/* ${id}\n ${id} */\nint x = 60'000; // ${id}\n`;
      fs.writeFileSync(copy, `${original}\n${tree === HOST_SRC ? comments : comments.replace("60'000", '60_000')}`);
      expect(sweep(copyTree)).toEqual([]);

      fs.writeFileSync(copy, `${original}\n${declare} "${id}";\n`);
      expect(sweep(copyTree)).toEqual([`${name}: ${id}`]);
    }
  });

  it.each([SRC, HOST_SRC])('at the end of every file of $name: the comment stripper swallows no code', (tree) => {
    const id = ALL_IDS[0] ?? '';
    const missed = filesOf(tree).filter(
      (file) => !idsIn(file, `${fs.readFileSync(file, 'utf8')}\nx = "${id}";\n`).includes(id),
    );
    expect(missed).toEqual([]);
  });
});
