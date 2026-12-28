// SC-001, SC-002; FR-001 to FR-007, FR-012: the hand-written Seraphis sidecar `plugins/seraphis/demo/metadata.json`
// (specs/krate-demo-phase18/plan.md section 3.8, section 7.1; tasks.md T024). No build: the sidecar is read through
// `readSidecar`, the presets through `listPresetFiles` over the repo tree. The parameters are held to Appendix A of
// Phase 13's spec, the pages to the plugin's committed presentation schema, the anchors to the headings of the manual.
// After lane W18 `phase18-data.test.mjs` checks the anchors against the rendered manual, so `pandocIdentifier` below is not
// its own proof.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { DEFAULT_PATTERN_DIR, loadPatterns } from '../../src/metadata/patterns.ts';
import { listPresetFiles } from '../../src/metadata/presets.ts';
import { checkIdentifiers, checkReferences } from '../../src/metadata/references.ts';
import { validateAuthoringViewShape, validateSidecarShape } from '../../src/metadata/schemas.ts';
import { readSidecar } from '../../src/metadata/sidecar.ts';
import type { AuthoringView, DemoParameter } from '../../src/metadata/types.ts';

const REPO = fileURLToPath(new URL('../../../../', import.meta.url));
const SIDECAR = path.join(REPO, 'plugins/seraphis/demo/metadata.json');
const MANUAL = path.join(REPO, 'plugins/seraphis/MANUAL.md');
const PLUGIN_IDS = path.join(REPO, 'plugins/seraphis/src/plugin_ids.h');
const PRESENTATION_SCHEMA = path.join(REPO, 'plugins/seraphis/tests/data/presentation-schema.r1.txt');
const PHASE13_SPEC = path.join(REPO, 'specs/krate-demo-phase13/spec.md');

/** FR-003: the seven pages and how many parameters each lists. */
const PAGES: Readonly<Record<string, number>> = {
  'page.cloud': 11,
  'page.morph': 13,
  'page.body': 13,
  'page.atmos': 17,
  'page.aether': 18,
  'page.fx': 16,
  'page.life_env': 10,
};
/** FR-003: shown only in the header or as a macro ring, so on no page. */
const WITHOUT_PAGE = [
  'global.master_gain',
  'global.polyphony',
  'global.seed',
  'global.soft_limit',
  'macro.bloom',
  'macro.dissolve',
  'macro.dream',
  'macro.entropy',
  'macro.gravity',
];
const MACROS = WITHOUT_PAGE.filter((id) => id.startsWith('macro.'));
/** FR-012, Phase 13 FR-037: what the open drawer covers. */
const COVERED = [
  'macros.macro_gravity',
  'macros.macro_dissolve',
  'macros.macro_entropy',
  'cloud_view.edit_mode',
  'cloud_view.blend',
  'cloud_view.tilt',
];
/** FR-007. */
const TERMS = ['Seraphis', 'Krate Audio', 'Aether', 'Atmos', 'Env', 'FX'];
/** FR-024a: the fixed sentence the main loop appends to a slow preset (plan section 3.8). */
const SLOW_SENTENCE = / (?:Slow to start: first audible after about \d+ ms\.|(?:Slow to start: )?[Nn]ot audible in the first 5 s\.)$/;
const PRESET_DESCRIPTION_MAX = 440;
const DESCRIPTION_MAX = 512;

const loaded = readSidecar(SIDECAR);
const sidecar = loaded.sidecar;
const manual = fs.readFileSync(MANUAL, 'utf8');

function sorted(ids: Iterable<string>): string[] {
  return [...ids].sort();
}

/** `plugin_ids.h:36`: the four words of `kProcessorUID`. */
function processorClassId(): string {
  const found = /kProcessorUID\(0x([0-9A-F]{8}), 0x([0-9A-F]{8}), 0x([0-9A-F]{8}), 0x([0-9A-F]{8})\)/.exec(
    fs.readFileSync(PLUGIN_IDS, 'utf8'),
  );
  if (found === null) throw new Error('plugin_ids.h has no kProcessorUID');
  return found.slice(1).join('');
}

/** The rows of Appendix A as `VST ID | title | semantic ID`. */
function appendixRows(): string[] {
  const lines = fs.readFileSync(PHASE13_SPEC, 'utf8').split(/\r?\n/);
  const start = lines.findIndex((line) => line.startsWith('## Appendix A'));
  if (start < 0) throw new Error('the Phase 13 spec has no Appendix A');
  const length = lines.slice(start + 1).findIndex((line) => line.startsWith('## '));
  const section = lines.slice(start + 1, length < 0 ? undefined : start + 1 + length);
  return section.flatMap((line) => {
    const row = /^\| (\d+) \| ([^|]+) \| `([^`]+)` \|/.exec(line);
    return row === null ? [] : [row.slice(1).join(' | ')];
  });
}

/** Page ID to the parameters related to the elements whose parent is that page. */
function schemaMembership(): Map<string, Set<string>> {
  const pages = new Map<string, Set<string>>();
  let parent = '';
  for (const line of fs.readFileSync(PRESENTATION_SCHEMA, 'utf8').split(/\r?\n/)) {
    if (line.startsWith('[')) parent = '';
    else if (line.startsWith('parent ')) parent = line.slice('parent '.length);
    else if (line.startsWith('related ') && parent.startsWith('page.')) {
      const related = line.slice('related '.length).split(/[\s,]+/).filter((id) => id !== '-' && id !== '');
      const members = pages.get(parent) ?? new Set<string>();
      for (const id of related) members.add(id);
      pages.set(parent, members);
    }
  }
  return pages;
}

/**
 * The identifier pandoc's `auto_identifiers` gives a heading (https://pandoc.org/MANUAL.html#extension-auto_identifiers):
 * formatting and punctuation go, except `_`, `-` and `.`; spaces become hyphens; letters become small; what stands before
 * the first letter goes.
 */
function pandocIdentifier(heading: string): string {
  return heading
    .replace(/[^\p{L}\p{N}\s_.-]/gu, '')
    .trim()
    .replace(/\s+/g, '-')
    .toLowerCase()
    .replace(/^[^\p{L}]+/u, '');
}

function manualAnchors(): string[] {
  let fenced = false;
  return manual.split(/\r?\n/).flatMap((line) => {
    if (line.startsWith('```')) fenced = !fenced;
    const heading = fenced ? null : /^#{1,6} (.+)$/.exec(line);
    return heading?.[1] === undefined ? [] : [pandocIdentifier(heading[1])];
  });
}

/** Whether `text` holds `word` as a whole, so that "Env" is not found inside "Envelope", nor "drawer" in "drawers". */
function hasWord(text: string, word: string): boolean {
  return new RegExp(`(?<![A-Za-z0-9_])${word.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}(?![A-Za-z0-9_])`).test(text);
}

function hintsWith(words: readonly string[]): readonly string[] {
  return sidecar.scenarioHints.filter((h) => words.every((word) => hasWord(h.description, word))).map((h) => h.id);
}

describe('the Seraphis sidecar', () => {
  it('validates against the sidecar schema and names the plugin, its class ID and its preset folder', () => {
    expect(validateSidecarShape(JSON.parse(fs.readFileSync(SIDECAR, 'utf8')))).toEqual([]);
    expect(sidecar.schemaVersion).toBe(1);
    expect(sidecar.plugin).toEqual({ id: 'seraphis', classId: processorClassId() });
    expect(loaded.presetRoot).toBe(path.join(REPO, 'plugins', 'seraphis', 'resources', 'presets'));
  });

  it('the 107 parameters are the rows of Appendix A, in both directions', () => {
    const expected = appendixRows();
    expect(expected).toHaveLength(107);
    expect(new Set(expected).size).toBe(107);
    const actual = sidecar.parameters.map((p) => `${String(p.vstId)} | ${p.title} | ${p.id}`);
    expect(actual).toHaveLength(107);
    expect(expected.filter((row) => !actual.includes(row)), 'missing in the sidecar').toEqual([]);
    expect(actual.filter((row) => !expected.includes(row)), 'not in Appendix A').toEqual([]);
  });

  it('exactly the seven drawer pages, with the parameters of their elements in the presentation schema', () => {
    expect(Object.fromEntries(sidecar.pages.map((p) => [p.id, p.parameterIds.length]))).toEqual(PAGES);
    expect(sidecar.pages).toHaveLength(7);
    const membership = schemaMembership();
    expect(sorted(membership.keys())).toEqual(sorted(Object.keys(PAGES)));
    for (const page of sidecar.pages) {
      expect(sorted(page.parameterIds), page.id).toEqual(sorted(membership.get(page.id) ?? []));
      expect(hasWord(page.description ?? '', 'drawer'), page.id).toBe(true);
    }
  });

  it('every parameter names its page, and the nine global and macro parameters name none', () => {
    for (const page of sidecar.pages) {
      expect(sorted(sidecar.parameters.filter((p) => p.page === page.id).map((p) => p.id)), page.id).toEqual(
        sorted(page.parameterIds),
      );
    }
    expect(sorted(sidecar.parameters.filter((p) => p.page === undefined).map((p) => p.id))).toEqual(WITHOUT_PAGE);
  });

  it('42 presets, the files on disk, in 7 categories of 6, each with a description and a use case', () => {
    expect(sidecar.presets).toHaveLength(42);
    const files = listPresetFiles(loaded.presetRoot).map((f) => f.relative);
    expect(sorted(sidecar.presets.map((p) => p.file))).toEqual(sorted(files));
    const counts = new Map<string, number>();
    for (const { file } of sidecar.presets) {
      const category = file.split('/')[0] ?? '';
      counts.set(category, (counts.get(category) ?? 0) + 1);
    }
    expect(Object.fromEntries(counts)).toEqual({
      Bells: 6,
      Choirs: 6,
      Cinematic: 6,
      Drones: 6,
      Motion: 6,
      Pads: 6,
      Textures: 6,
    });
    for (const preset of sidecar.presets) {
      const description = preset.description ?? '';
      expect(description, preset.id).not.toBe('');
      expect(description.replace(SLOW_SENTENCE, '').length, preset.id).toBeLessThanOrEqual(PRESET_DESCRIPTION_MAX);
      expect(description.length, preset.id).toBeLessThanOrEqual(DESCRIPTION_MAX);
      expect((preset.useCases ?? []).length, preset.id).toBeGreaterThanOrEqual(1);
    }
  });

  it('the open drawer covers exactly the six elements of FR-012', () => {
    expect(sidecar.coveredElements).toHaveLength(1);
    const [relation] = sidecar.coveredElements ?? [];
    expect(relation?.panelId).toBe('drawer');
    expect(relation?.elementIds).toHaveLength(6);
    expect(sorted(relation?.elementIds ?? [])).toEqual(sorted(COVERED));
  });

  it('identifiers are unique across kinds and every reference resolves', () => {
    // The dump facts are placeholders (the generator takes them from the plugin); the rules read only the sidecar's
    // identifiers and relations, so the checks are the generator's own.
    const parameters: DemoParameter[] = sidecar.parameters.map((p) => ({
      id: p.id,
      name: p.name ?? p.title,
      description: p.description,
      type: 'continuous',
      normalizedRange: [0, 1],
      defaultNormalizedValue: 0,
      displayUnit: '',
      displayFormat: { kind: 'current', display: '' },
      isAutomatable: true,
      isReadOnly: false,
      ...(p.page === undefined ? {} : { page: p.page }),
      ...(p.section === undefined ? {} : { section: p.section }),
      ...(p.relatedParameterIds === undefined ? {} : { relatedParameterIds: p.relatedParameterIds }),
      ...(p.documentationSectionIds === undefined ? {} : { documentationSectionIds: p.documentationSectionIds }),
    }));
    const patterns = loadPatterns(DEFAULT_PATTERN_DIR).patterns;
    const view: AuthoringView = {
      plugin: { id: sidecar.plugin.id, name: 'Seraphis', vendor: 'Krate Audio', version: '0.0.0' },
      parameters,
      pages: sidecar.pages,
      features: sidecar.features,
      presets: sidecar.presets.map((p) => {
        const [category = '', file = ''] = p.file.split('/');
        return {
          id: p.id,
          name: file.replace(/\.vstpreset$/, ''),
          category,
          ...(p.description === undefined ? {} : { description: p.description }),
          ...(p.tags === undefined ? {} : { tags: p.tags }),
          ...(p.useCases === undefined ? {} : { useCases: p.useCases }),
        };
      }),
      scenarioHints: sidecar.scenarioHints,
      patterns,
      ...(sidecar.pronunciation === undefined ? {} : { pronunciation: sidecar.pronunciation }),
      ...(sidecar.coveredElements === undefined ? {} : { coveredElements: sidecar.coveredElements }),
    };
    expect(validateAuthoringViewShape(view)).toEqual([]);
    expect(() => {
      checkIdentifiers(view);
    }).not.toThrow();
    expect(() => {
      checkReferences(view);
    }).not.toThrow();
  });
});

describe('grounding', () => {
  it('every anchor is a heading of the manual, and every entry but a preset has one', () => {
    expect(pandocIdentifier('The Drawer: Life/Env Tab')).toBe('the-drawer-lifeenv-tab');
    expect(pandocIdentifier('Gravity — *"Air-to-stone axis"* (bipolar)')).toBe('gravity-air-to-stone-axis-bipolar');
    const anchors = manualAnchors();
    expect(anchors).toContain('the-drawer-lifeenv-tab');
    expect(anchors).toContain('gravity-air-to-stone-axis-bipolar');
    // Pandoc numbers a repeated heading; this function does not, so it is right only while none repeats.
    expect(new Set(anchors).size).toBe(anchors.length);

    for (const entry of [...sidecar.parameters, ...sidecar.pages, ...sidecar.features, ...sidecar.scenarioHints]) {
      const cited = entry.documentationSectionIds ?? [];
      expect(cited.length, entry.id).toBeGreaterThanOrEqual(1);
      expect(cited.filter((anchor) => !anchors.includes(anchor)), entry.id).toEqual([]);
    }
  });

  it('each page and each of the five macros has a feature, and no feature is without a parameter', () => {
    for (const page of sidecar.pages) {
      expect(sidecar.features.some((f) => (f.relatedPageIds ?? []).includes(page.id)), page.id).toBe(true);
    }
    expect(MACROS).toHaveLength(5);
    for (const macro of MACROS) {
      expect(sidecar.features.some((f) => f.relatedParameterIds.includes(macro)), macro).toBe(true);
    }
    for (const feature of sidecar.features) {
      expect(feature.relatedParameterIds.length, feature.id).toBeGreaterThanOrEqual(1);
    }
  });

  it('the pronunciation list has the six terms, and every term occurs in the manual', () => {
    const terms = (sidecar.pronunciation ?? []).map((e) => e.term);
    expect(TERMS.filter((term) => !terms.includes(term))).toEqual([]);
    for (const term of terms) expect(hasWord(manual, term), term).toBe(true);
  });

  it('a hint says that the drawer is opened by expand or entry.panels', () => {
    expect(hintsWith(['drawer', 'expand', 'entry.panels'])).toHaveLength(1);
  });

  it('a hint names the six elements that the open drawer covers', () => {
    expect(hintsWith(['drawer', ...COVERED])).toHaveLength(1);
  });

  it('a hint names the first envelope stage and the release for a short demonstration', () => {
    expect(hintsWith(['env.stage_one', 'env.release'])).toHaveLength(1);
  });

  it('a hint says that the constellation needs a sounding note', () => {
    expect(hintsWith(['constellation', 'note'])).toHaveLength(1);
  });
});
