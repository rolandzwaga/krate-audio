// The presentation half of the schedule compiler (specs/krate-demo-phase12/plan.md section 3.10, PD9; tasks.md T062;
// spec FR-021, FR-022, FR-059, SC-010 `pageTabs`): `select_page` and `entry.pageId` compile to the page's tabs, and
// `entry.panels` is carried.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it, vi } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledSegment } from '../../src/engine/compile.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import type * as PresentationState from '../../src/validator/presentation-state.ts';
import { DEMO_FILES_DIR, demoBytes, exampleContext, oneSegmentFile, presentationContext, readFixtureJson } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** While `noTabs` is true no page has a tab: the validator refuses such a file, so only a defect gets it to `compile`. */
const seam = vi.hoisted(() => ({ noTabs: false }));
vi.mock('../../src/validator/presentation-state.ts', async (importOriginal) => {
  const original = await importOriginal<typeof PresentationState>();
  const indexSchema: typeof original.indexSchema = (schema) => {
    const index = original.indexSchema(schema);
    return seam.noTabs ? { ...index, pageTabs: () => undefined } : index;
  };
  return { ...original, indexSchema };
});

type Json = Record<string, unknown>;
const tmp = useTempDir('krate-demo-p12-compile-');

const wait = (durationMs: number): Json => ({ type: 'wait', durationMs });
const NOTE: Json = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 };
const page = (pageId: string): Json => ({ type: 'select_page', pageId });

/** Validates `doc` without an error, then compiles it, with `noTabs` during the compilation only. */
async function compiledOf(doc: unknown, context: ValidationContext, noTabs = false): Promise<CompiledSegment> {
  const bytes = demoBytes(doc);
  const { report, validated } = validateDemo(bytes, context);
  expect(report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (validated === undefined) throw new Error('not issued');
  const demoFilePath = path.join(tmp.path, 'demo.json');
  fs.writeFileSync(demoFilePath, bytes);
  const { sampleRate, blockSize } = validated.runConfiguration;
  seam.noTabs = noTabs;
  try {
    const [segment] = (await compile(validated, { demoFilePath, sampleRate, blockSize })).segments;
    if (segment === undefined) throw new Error('no segment');
    return segment;
  } finally {
    seam.noTabs = false;
  }
}

/** The example documents with `main.filter_tab`, a tab inside the tab `page.filter`, as a page of the catalog. */
function nestedPageContext(): ValidationContext {
  const context = presentationContext();
  const { snapshot } = context;
  const filter = snapshot.authoring.pages.find((p) => p.id === 'page.filter');
  if (filter === undefined) throw new Error('no page.filter');
  const pages = [...snapshot.authoring.pages, { ...filter, id: 'main.filter_tab', name: 'Filter controls' }];
  return { ...context, snapshot: { ...snapshot, authoring: { ...snapshot.authoring, pages } } };
}

describe('T062 select_page and entry.pageId compile to tabs', () => {
  it('a top-level page is its own tab; a nested one has its ancestor tabs before it, outermost first', async () => {
    const actions = [page('page.filter'), wait(300), page('page.main'), wait(300), page('main.filter_tab'), wait(300), NOTE, wait(2500)];
    const s = await compiledOf(oneSegmentFile(actions), nestedPageContext());
    expect(s.liveActions).toStrictEqual([
      { path: '/segments/0/actions/0', type: 'select_page', atMs: 0, sample: 0, timingClass: 'must_complete',
        pageId: 'page.filter', pageTabs: ['page.filter'] },
      { path: '/segments/0/actions/2', type: 'select_page', atMs: 300, sample: 14400, timingClass: 'must_complete',
        pageId: 'page.main', pageTabs: ['page.main'] },
      { path: '/segments/0/actions/4', type: 'select_page', atMs: 600, sample: 28800, timingClass: 'must_complete',
        pageId: 'main.filter_tab', pageTabs: ['page.filter', 'main.filter_tab'] },
    ]);
    expect(s.entry).toStrictEqual({ parameters: [] });
  });

  it('entry.pageId becomes entry.page with the same tabs, beside the preset and the parameters', async () => {
    const entry = { presetId: 'preset.pad.wide', parameters: [{ parameterId: 'filter.cutoff', value: 0.3 }], pageId: 'main.filter_tab' };
    const s = await compiledOf(oneSegmentFile([NOTE, wait(3000)], { segment: { entry } }), nestedPageContext());
    expect(s.entry).toStrictEqual({
      presetId: 'preset.pad.wide', parameters: [{ parameterId: 'filter.cutoff', value: 0.3 }],
      page: { pageId: 'main.filter_tab', tabs: ['page.filter', 'main.filter_tab'] },
    });
    expect(s.liveActions).toEqual([]);
  });

  it('FR-059 each page of the fixture plugin\'s snapshot compiles to exactly the tab of the same ID', async () => {
    const file = path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json');
    const snapshot = readSnapshot(file);
    if (snapshot.presentation === undefined) throw new Error('the fixture snapshot has no presentation schema');
    const context: ValidationContext = {
      snapshot, snapshotSha256: sha256Hex(fs.readFileSync(file)),
      pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
      presentationSchema: snapshot.presentation.schema, presentationCapabilities: snapshot.presentation.capabilities,
    };
    const references = [{ catalog: 'output.gain' }];
    for (const id of ['main.controls_tab', 'main.about_tab']) {
      const s = await compiledOf(oneSegmentFile([page(id), wait(300), NOTE, wait(3000)], {
        segment: { documentationReferences: references, entry: { pageId: id } }, narration: { references },
        top: { pluginId: 'fixture', pluginVersion: snapshot.build.pluginVersion },
      }), context);
      expect(s.liveActions.map((a) => [a.pageId, a.pageTabs])).toEqual([[id, [id]]]);
      expect(s.entry.page).toEqual({ pageId: id, tabs: [id] });
    }
  });

  it('a page without a tab is an invariant error naming the page and its place', async () => {
    const action = oneSegmentFile([page('page.filter'), wait(300), NOTE, wait(3000)]);
    await expect(compiledOf(action, presentationContext(), true))
      .rejects.toThrow('compile invariant: the page page.filter at /segments/0/actions/0 has no tab');
    const entry = oneSegmentFile([NOTE, wait(3000)], { segment: { entry: { pageId: 'page.filter' } } });
    await expect(compiledOf(entry, presentationContext(), true))
      .rejects.toThrow('compile invariant: the page page.filter at /segments/0/entry has no tab');
  });
});

describe('T062 entry.panels', () => {
  it('is copied; without it the entry has no such member', async () => {
    const panels = [{ elementId: 'env.envelope_panel', expanded: true }];
    const file = (entry: Json): unknown => oneSegmentFile([NOTE, wait(3000)], { segment: { entry } });
    expect((await compiledOf(file({ panels }), presentationContext())).entry).toStrictEqual({ parameters: [], panels });
    expect((await compiledOf(file({ pageId: 'page.main', panels }), presentationContext())).entry)
      .toStrictEqual({ parameters: [], page: { pageId: 'page.main', tabs: ['page.main'] }, panels });
  });
});

describe('T062 a file without a page or a panel', () => {
  it('compiles to the same segment with and without the presentation documents', async () => {
    const doc = oneSegmentFile([
      { type: 'load_preset', presetId: 'preset.bass.round' }, wait(300),
      { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.9, rampDurationMs: 1000 }, NOTE, wait(3000),
    ], { segment: { entry: { parameters: [{ parameterId: 'filter.resonance', value: 0.4 }] } } });
    const plain = await compiledOf(doc, exampleContext());
    expect(await compiledOf(doc, presentationContext())).toStrictEqual(plain);
    expect(plain.entry).toStrictEqual({ parameters: [{ parameterId: 'filter.resonance', value: 0.4 }] });
    expect(plain.liveActions).toStrictEqual([{ path: '/segments/0/actions/0', type: 'load_preset', atMs: 0, sample: 0,
      timingClass: 'must_complete', presetId: 'preset.bass.round' }]);
  });

  it('show-filter-cutoff.json, whose actions name elements only, gets no page member', async () => {
    const s = await compiledOf(readFixtureJson('example/show-filter-cutoff.json'),
      exampleContext({ presentationSchema: readFixtureJson('example/presentation-schema.json') }));
    expect(s.entry).toStrictEqual({ parameters: [] });
    expect(s.liveActions).toHaveLength(3);
    for (const a of s.liveActions) expect('pageTabs' in a, a.path).toBe(false);
  });
});
