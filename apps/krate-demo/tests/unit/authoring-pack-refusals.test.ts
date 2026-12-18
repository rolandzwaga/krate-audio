// buildPack's two defect refusals (specs/krate-demo-phase8/tasks.md T030, correction 9; plan section 3.2, PD9 and
// section 7.2; spec FR-013, FR-022, SC-004): one snapshot feeds both the catalog and the validator's tables, so neither
// refusal can be reached with real inputs. The two check modules are mocked, each delegating to the real function unless
// a case overrides it (the precedent tests/unit/validator-semantic.test.ts:31-33), which proves that buildPack calls
// both, with the right values, and refuses on their result. T040 appends the case that exportPack, refused by either,
// writes nothing.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { beforeEach, describe, expect, it, vi } from 'vitest';

import { buildPack } from '../../src/authoring/build-pack.ts';
import { buildCatalog } from '../../src/authoring/catalog.ts';
import { validateCatalogShape } from '../../src/authoring/catalog-schema.ts';
import { checkCatalogComplete } from '../../src/authoring/complete.ts';
import type { CatalogDifference } from '../../src/authoring/complete.ts';
import { PackError } from '../../src/authoring/errors.ts';
import { exportPack } from '../../src/authoring/export.ts';
import { authoringView } from '../../src/metadata/views.ts';
import { tables } from '../../src/validator/tables.ts';
import { examplePackInput, writeExampleTree } from '../helpers/authoring-fixtures.ts';
import { exampleSnapshot } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

vi.mock('../../src/authoring/catalog-schema.ts', async () => {
  const actual = await vi.importActual<typeof import('../../src/authoring/catalog-schema.ts')>(
    '../../src/authoring/catalog-schema.ts',
  );
  return { ...actual, validateCatalogShape: vi.fn(actual.validateCatalogShape) };
});
vi.mock('../../src/authoring/complete.ts', async () => {
  const actual = await vi.importActual<typeof import('../../src/authoring/complete.ts')>('../../src/authoring/complete.ts');
  return { ...actual, checkCatalogComplete: vi.fn(actual.checkCatalogComplete) };
});

const shapeSpy = vi.mocked(validateCatalogShape);
const completeSpy = vi.mocked(checkCatalogComplete);

beforeEach(() => {
  // mockClear keeps the delegating implementation and drops any unconsumed per-case override.
  shapeSpy.mockClear();
  completeSpy.mockClear();
});

/** The PackError `run` throws; fails the test when it throws nothing or something else. */
function packErrorOf(run: () => unknown): PackError {
  try {
    run();
  } catch (error) {
    if (error instanceof PackError) return error;
    throw error;
  }
  throw new Error('expected a PackError, nothing was thrown');
}

describe('buildPack refusals', () => {
  it('FR-022 buildPack refuses E_CATALOG_INCOMPLETE when checkCatalogComplete returns one difference', () => {
    const difference: CatalogDifference = {
      list: 'parameters',
      id: 'osc.planted_level',
      kind: 'missing',
      message: 'catalog parameters lacks "osc.planted_level", which the validator\'s tables list',
    };
    completeSpy.mockReturnValueOnce([difference]);
    const error = packErrorOf(() => buildPack(examplePackInput()));
    expect(error.code).toBe('E_CATALOG_INCOMPLETE');
    expect(error.message).toContain(difference.message);
    expect(completeSpy).toHaveBeenCalledTimes(1);
  });

  it('FR-013 buildPack refuses E_CATALOG_INVALID when validateCatalogShape returns one issue', () => {
    const issue = { keyword: 'required', instancePath: '/limits', message: "must have required property 'plantedLimit'" };
    shapeSpy.mockReturnValueOnce([issue]);
    const error = packErrorOf(() => buildPack(examplePackInput()));
    expect(error.code).toBe('E_CATALOG_INVALID');
    expect(error.message).toContain(issue.keyword);
    expect(error.message).toContain(issue.instancePath);
    expect(shapeSpy).toHaveBeenCalledTimes(1);
    // The shape refusal comes before the completeness check.
    expect(completeSpy).not.toHaveBeenCalled();
  });

  it('with the real modules buildPack calls each exactly once', () => {
    const input = examplePackInput();
    const expectedTables = tables(input.snapshot);
    const expectedCatalog = buildCatalog({
      view: authoringView(input.snapshot),
      tables: expectedTables,
      snapshotSha256: input.snapshotSha256,
      pluginBuild: input.pluginBuild,
      krateDemoVersion: input.krateDemoVersion,
      formatVersion: 1,
    });

    buildPack(input);

    expect(shapeSpy).toHaveBeenCalledTimes(1);
    expect(shapeSpy).toHaveBeenCalledWith(expectedCatalog);
    expect(completeSpy).toHaveBeenCalledTimes(1);
    expect(completeSpy).toHaveBeenCalledWith(expectedCatalog, expectedTables);
    // Both checks judge the one catalog the pack serialises.
    expect(completeSpy.mock.calls[0]?.[0]).toBe(shapeSpy.mock.calls[0]?.[0]);
    expect(shapeSpy).toHaveReturnedWith([]);
    expect(completeSpy).toHaveReturnedWith([]);
  });
});

describe('exportPack on a buildPack refusal (T040, correction 9)', () => {
  const temp = useTempDir('krate-demo-p8-pack-refusals-');

  it.each(['E_CATALOG_INCOMPLETE', 'E_CATALOG_INVALID'] as const)(
    'exportPack leaves no pack directory and no staging directory on either refusal (%s)',
    async (code) => {
      // The fixture project on the example snapshot with the fixture's build, and the neutral tree at its version.
      const fix = await buildFixtureProject(temp.path, {
        record: 'roots',
        snapshot: (s) => ({
          ...exampleSnapshot(),
          build: s.build,
          plugin: { ...exampleSnapshot().plugin, version: s.build.pluginVersion },
        }),
      });
      const examplesRoot = path.join(temp.path, 'ex');
      writeExampleTree(examplesRoot, { pluginVersion: fix.snapshot().build.pluginVersion });
      const outDir = path.join(temp.path, 'out');
      fs.mkdirSync(outDir);
      const before = listTree(temp.path);
      const outBefore = listTree(outDir);

      if (code === 'E_CATALOG_INCOMPLETE') {
        completeSpy.mockReturnValueOnce([
          { list: 'parameters', id: 'osc.planted_level', kind: 'missing', message: 'planted difference' },
        ]);
      } else {
        shapeSpy.mockReturnValueOnce([{ keyword: 'required', instancePath: '/limits', message: 'planted issue' }]);
      }

      let thrown: unknown;
      try {
        await exportPack({ projectDir: fix.dir, outDir, env: fix.env, krateDemoVersion: '0.1.0', examplesRoot });
      } catch (error) {
        thrown = error;
      }
      expect(thrown).toBeInstanceOf(PackError);
      expect((thrown as PackError).code).toBe(code);
      expect(listTree(outDir)).toEqual(outBefore);
      expect(listTree(temp.path)).toEqual(before);
    },
  );
});
