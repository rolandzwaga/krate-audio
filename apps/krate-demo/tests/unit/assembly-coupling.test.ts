// SC-014 (specs/krate-demo-phase15/tasks.md T063; plan section 7.2; FR-056, FR-057): the compositor knows narration only
// through the types of src/narration/index.ts, and runs unchanged with the fixture importer in place of the real one.
// The corrected sentence of the interface's comment is pinned in engine-narration-seam.test.ts.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { previewCommand } from '../../src/cli/preview.ts';
import { createNarrationImporter } from '../../src/narration/importer.ts';
import type { NarrationFit, NarrationImporter } from '../../src/narration/index.ts';
import { buildAssemblyProject } from '../helpers/assembly-project.ts';
import { fakeFfmpeg } from '../helpers/fake-ffmpeg.ts';
import { fixtureImporter } from '../helpers/fixture-importer.ts';
import { runtimeSpecifiers } from '../helpers/import-graph.ts';
import { stripComments } from '../helpers/strip-comments.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const PACKAGE_DIR = fileURLToPath(new URL('../..', import.meta.url));

describe('SC-014: the same assembly from either importer', () => {
  const temp = useTempDir('krate-demo-p15-coupling-');

  it("the fixture importer with the real importer's fit", async () => {
    const project = await buildAssemblyProject(temp.path);
    const file = path.join(project.dir, 'render', 'preview-assembly.json');
    const assemblyWith = async (importer: NarrationImporter): Promise<string> => {
      fs.rmSync(file, { force: true });
      const io = project.io();
      const code = await previewCommand([project.dir], io, project.deps(fakeFfmpeg(), { createNarration: () => importer }));
      expect(code, io.err()).toBe(0);
      return fs.readFileSync(file, 'utf8');
    };

    const real = createNarrationImporter();
    const fit = await real.fit(await project.open());
    const fixtureWith = (given: NarrationFit): NarrationImporter => ({
      ...fixtureImporter(),
      fit: () => Promise.resolve(given),
      readiness: (inputs) => real.readiness(inputs),
      writeTrackTo: (inputs, used, target) => real.writeTrackTo(inputs, used, target),
    });

    const expected = await assemblyWith(real);
    expect(await assemblyWith(fixtureWith(fit))).toBe(expected);

    // The fit is the fixture's: another one gives another assembly.
    const shorter: NarrationFit = { ...fit, items: fit.items.map((item) => (item.kind === 'gap' ? item
      : { ...item, narration: { ...item.narration, endMs: item.narration.endMs - 100 } })) };
    expect(await assemblyWith(fixtureWith(shorter))).not.toBe(expected);
  });
});

// ---- The imports ---------------------------------------------------------------------------------------------------------

const ASSEMBLY_FILES = fs.readdirSync(path.join(PACKAGE_DIR, 'src', 'assembly'), { recursive: true, encoding: 'utf8' })
  .filter((name) => name.endsWith('.ts'))
  .map((name) => `src/assembly/${name.split(path.sep).join('/')}`)
  .sort();

/** An `import(...)` whose argument is not one quoted text, so that no scan can tell what it loads. */
const COMPUTED_IMPORT = /\bimport\s*\((?!\s*['"][^'"]+['"]\s*\))/g;
/** Every quoted relative path, whatever statement it is in: also a type import, which `runtimeSpecifiers` leaves out. */
const RELATIVE_PATH = /['"`](\.{1,2}\/[^'"`\n]*)['"`]/g;

const intoNarration = (file: string, specifier: string): boolean =>
  `${path.posix.join(path.posix.dirname(file), specifier)}/`.startsWith('src/narration/');

/** What one module's text imports from src/narration/ at run time, and every import of unknown target. */
function runtimeImports(file: string, text: string): readonly string[] {
  return [
    ...runtimeSpecifiers(text).filter((specifier) => intoNarration(file, specifier)),
    ...Array.from(stripComments(text).matchAll(COMPUTED_IMPORT), () => 'computed import'),
  ].map((found) => `${file}: ${found}`);
}

/** Every path into src/narration/ in one module's text, that of a type import too. */
function allPaths(file: string, text: string): readonly string[] {
  return Array.from(stripComments(text).matchAll(RELATIVE_PATH), (match) => match[1] ?? '')
    .filter((specifier) => intoNarration(file, specifier));
}

describe('SC-014: the import scan over src/assembly/', () => {
  const read = (file: string): string => fs.readFileSync(path.join(PACKAGE_DIR, file), 'utf8');

  it('no run-time import of src/narration/, and type imports of its index.ts only', () => {
    expect(ASSEMBLY_FILES).toEqual(expect.arrayContaining(['src/assembly/build.ts', 'src/assembly/compositor.ts']));
    expect(ASSEMBLY_FILES.flatMap((file) => runtimeImports(file, read(file)))).toEqual([]);
    expect(new Set(ASSEMBLY_FILES.flatMap((file) => allPaths(file, read(file))))).toEqual(new Set(['../narration/index.ts']));
  });

  it("the scan's own cases: it refuses a planted import", () => {
    const file = 'src/assembly/build.ts';
    const planted = (line: string): string => `${line}\n${read(file)}`;
    for (const line of [
      "import { createNarrationImporter } from '../narration/importer.ts';",
      "import {\n  createNarrationImporter,\n} from '../narration/importer.ts';",
      "import { type NarrationFit } from '../narration/importer.ts';", // kept at run time (verbatimModuleSyntax)
      "import '../narration/importer.ts';",
      "export * from '../narration/importer.ts';",
      "const narration = await import('../narration/importer.ts');",
    ]) {
      expect(runtimeImports(file, planted(line)), line).toEqual([`${file}: ../narration/importer.ts`]);
    }
    expect(runtimeImports(file, planted('await import(name);'))).toEqual([`${file}: computed import`]);

    const typeOfAnother = planted("import type { NarrationFs } from '../narration/wav-writer.ts';");
    expect(runtimeImports(file, typeOfAnother)).toEqual([]);
    expect(allPaths(file, typeOfAnother)).toEqual(['../narration/wav-writer.ts']);
  });
});
