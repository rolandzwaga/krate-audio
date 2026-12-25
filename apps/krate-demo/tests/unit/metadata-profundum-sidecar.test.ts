// SC-006, SC-012, SC-024, SC-025, SC-026 (the gate halves, on the file alone); FR-060, FR-064 to FR-066: the hand-written
// Profundum sidecar `plugins/profundum/demo/metadata.json` (specs/krate-demo-phase6/plan.md section 3.21, PD13, PD15,
// section 7.2 row `metadata-profundum-sidecar.test.ts`; tasks.md T031). No build: the sidecar is read through
// `readSidecar`, the presets through `listPresetFiles` over the repo tree, the patterns through `loadPatterns`. The A / B
// oracle `tests/fixtures/metadata/profundum-ab-parameters.json` is the `SoundParamRow` packs' list (62, plan section 13
// decision 3, ruled 2026-12-18), never a reading of the manual. Lane P6 proves the live halves against the built plugin.
// Phase 14 SC-014, FR-041: `Profundum's list` holds the pronunciation list to the sidecar and the manual.

import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { DEFAULT_PATTERN_DIR, loadPatterns } from '../../src/metadata/patterns.ts';
import { listPresetFiles } from '../../src/metadata/presets.ts';
import { checkIdentifiers, checkReferences } from '../../src/metadata/references.ts';
import { validateAuthoringViewShape, validateSidecarShape } from '../../src/metadata/schemas.ts';
import { readSidecar } from '../../src/metadata/sidecar.ts';
import type { AuthoringView, DemoParameter, SidecarParameter } from '../../src/metadata/types.ts';

const SIDECAR = fileURLToPath(new URL('../../../../plugins/profundum/demo/metadata.json', import.meta.url));
const MANUAL = fileURLToPath(new URL('../../../../plugins/profundum/MANUAL.md', import.meta.url));
const ORACLE = fileURLToPath(new URL('../fixtures/metadata/profundum-ab-parameters.json', import.meta.url));
const PARAMETER_IDS = fileURLToPath(new URL('../../host/tests/data/profundum-parameter-ids.json', import.meta.url));

/** `plugin_ids.h:107`, `kProcessorUID`. */
const CLASS_ID = '94C64960F7E844BEB439A0F395AF84C9';
/** The host-mapped performance parameters, hidden (`plugin_ids.h:139-142`, roadmap :1047-1048). */
const HIDDEN = [4, 5, 6, 7];
/** `plugin_ids.h`: kVoiceModeId, kCoreBodyId, kMorphModAmountId, kNotePortamentoId, kMorphEditTargetId. */
const VOICE_MODE = 1;
const CORE_BODY = 201;
const MORPH_MOD_AMOUNT = 1004;
const NOTE_PORTAMENTO = 412;
const EDIT_TARGET = 1001;
const EDIT_TARGET_ID = 'morph.edit_target';
/** PD15's fixed per-endpoint marker. */
const PER_ENDPOINT = 'Per endpoint:';
/** DS14's manual anchor form. */
const ANCHOR = /^[a-z0-9]+(?:[-_.][a-z0-9]+)*$/;

const loaded = readSidecar(SIDECAR);
const sidecar = loaded.sidecar;

function readJson(file: string): unknown {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function numbers(value: unknown, member: string): readonly number[] {
  const list = (value as Readonly<Record<string, unknown>>)[member];
  if (!Array.isArray(list) || !list.every((n) => Number.isInteger(n))) throw new Error(`${member} is not a list of integers`);
  return list as number[];
}

function byVstId(vstId: number): SidecarParameter {
  const found = sidecar.parameters.find((p) => p.vstId === vstId);
  if (found === undefined) throw new Error(`no sidecar parameter has vstId ${String(vstId)}`);
  return found;
}

function page(id: string): { readonly parameterIds: readonly string[]; readonly parentPageId?: string } {
  const found = sidecar.pages.find((p) => p.id === id);
  if (found === undefined) throw new Error(`no page ${id}`);
  return found;
}

describe('the Profundum sidecar', () => {
  it('validates against the sidecar schema', () => {
    expect(validateSidecarShape(readJson(SIDECAR))).toEqual([]);
    expect(sidecar.schemaVersion).toBe(1);
    expect(sidecar.plugin).toEqual({ id: 'profundum', classId: CLASS_ID });
    expect(sidecar.presetRoot).toBe('../resources/presets');
  });

  it('73 presets, each with description and a useCase', () => {
    expect(sidecar.presets).toHaveLength(73);
    for (const preset of sidecar.presets) {
      expect(preset.description ?? '', preset.id).not.toBe('');
      expect((preset.useCases ?? []).length, preset.id).toBeGreaterThanOrEqual(1);
    }
    const files = listPresetFiles(loaded.presetRoot).map((f) => f.relative);
    expect([...sidecar.presets.map((p) => p.file)].sort()).toEqual([...files].sort());
    const counts = new Map<string, number>();
    for (const file of files) {
      const category = file.split('/')[0] ?? '';
      counts.set(category, (counts.get(category) ?? 0) + 1);
    }
    expect(Object.fromEntries([...counts].sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0)))).toEqual({
      Animated: 9,
      Driven: 15,
      Harmonic: 10,
      Kicks: 11,
      Plucked: 8,
      Resonant: 8,
      Sub: 12,
    });
  });

  it('91 parameters, none with vstId 4..7', () => {
    expect(sidecar.parameters).toHaveLength(91);
    const vstIds = sidecar.parameters.map((p) => p.vstId);
    for (const hidden of HIDDEN) expect(vstIds).not.toContain(hidden);
    const expected = numbers(readJson(PARAMETER_IDS), 'ids').filter((id) => !HIDDEN.includes(id));
    expect(expected).toHaveLength(91);
    expect([...vstIds].sort((a, b) => a - b)).toEqual([...expected].sort((a, b) => a - b));
  });

  it('every description-bearing entry has a DS14 anchor', () => {
    const entries = [
      ...sidecar.parameters,
      ...sidecar.pages.filter((p) => p.description !== undefined),
      ...sidecar.features,
      ...sidecar.scenarioHints,
    ];
    expect(entries.length).toBeGreaterThan(91);
    for (const entry of entries) {
      const anchors = entry.documentationSectionIds ?? [];
      expect(anchors.length, entry.id).toBeGreaterThanOrEqual(1);
      for (const anchor of anchors) expect(anchor, entry.id).toMatch(ANCHOR);
    }
  });

  it('Core Body has page sections, listed by main and sections; Morph Mod Amount listed by main and modulation; Note Portamento has no page and is listed by sections only; Voice Mode is listed nowhere', () => {
    const coreBody = byVstId(CORE_BODY);
    expect(coreBody.page).toBe('page.sections');
    expect(page('page.main').parameterIds).toContain(coreBody.id);
    expect(page('page.sections').parameterIds).toContain(coreBody.id);

    const morphModAmount = byVstId(MORPH_MOD_AMOUNT);
    expect(page('page.main').parameterIds).toContain(morphModAmount.id);
    expect(page('page.modulation').parameterIds).toContain(morphModAmount.id);

    const portamento = byVstId(NOTE_PORTAMENTO);
    expect(portamento.page).toBeUndefined();
    expect(sidecar.pages.filter((p) => p.parameterIds.includes(portamento.id)).map((p) => p.id)).toEqual(['page.sections']);

    const voiceMode = byVstId(VOICE_MODE);
    expect(voiceMode.page).toBeUndefined();
    for (const p of sidecar.pages) expect(p.parameterIds, p.id).not.toContain(voiceMode.id);

    expect(sidecar.pages.map((p) => p.id).sort()).toEqual(
      ['page.advanced', 'page.main', 'page.modulation', 'page.sections', 'page.settings'],
    );
    for (const tab of ['page.sections', 'page.modulation', 'page.settings']) {
      expect(page(tab).parentPageId, tab).toBe('page.advanced');
    }
    for (const p of sidecar.parameters) {
      expect(p).not.toHaveProperty('pageIds');
      if (p.page !== undefined) expect(page(p.page).parameterIds, p.id).toContain(p.id);
    }
  });

  it('the per-endpoint parameters (descriptions starting "Per endpoint:") equal the oracle set and each relates Edit Target', () => {
    const oracle = readJson(ORACLE);
    const ids = numbers(oracle, 'ids');
    expect(ids).toHaveLength(62);
    expect(new Set(ids).size).toBe(62);

    const editTarget = byVstId(EDIT_TARGET);
    expect(editTarget.id).toBe(EDIT_TARGET_ID);

    const perEndpoint = sidecar.parameters.filter((p) => p.description.startsWith(PER_ENDPOINT));
    expect(perEndpoint.map((p) => p.vstId).sort((a, b) => a - b)).toEqual([...ids].sort((a, b) => a - b));
    for (const p of perEndpoint) expect(p.relatedParameterIds ?? [], p.id).toContain(EDIT_TARGET_ID);

    // The marker means one thing: no other text of the sidecar carries it.
    const others = [
      ...sidecar.parameters.filter((p) => !p.description.startsWith(PER_ENDPOINT)).map((p) => p.description),
      ...sidecar.parameters.map((p) => p.description.slice(PER_ENDPOINT.length)),
      ...sidecar.pages.map((p) => p.description ?? ''),
      ...sidecar.features.map((f) => f.description),
      ...sidecar.features.flatMap((f) => f.demonstrationHints ?? []),
      ...sidecar.presets.map((p) => p.description ?? ''),
      ...sidecar.scenarioHints.map((h) => h.description),
    ];
    for (const text of others) expect(text).not.toContain(PER_ENDPOINT);
  });

  it('the Bass Morph feature relates Edit Target', () => {
    const bassMorph = sidecar.features.find((f) => f.id === 'feature.bass_morph');
    expect(bassMorph).toBeDefined();
    expect(bassMorph?.relatedParameterIds).toContain(EDIT_TARGET_ID);
    expect(bassMorph?.documentationSectionIds).toContain('bass-morph');
    expect(bassMorph?.description).toMatch(/endpoint A/);
    expect(bassMorph?.description).toMatch(/endpoint B/);
  });

  it("Edit Target's description says it changes which endpoint the sound parameters show and write, never the sound", () => {
    const description = byVstId(EDIT_TARGET).description;
    expect(description).toMatch(/sound parameters show and write/);
    expect(description).toMatch(/never changes the sound/);
    expect(description.startsWith(PER_ENDPOINT)).toBe(false);
  });

  it('every suggestedMidiPatternId names a repo pattern', () => {
    const patternIds = new Set(loadPatterns(DEFAULT_PATTERN_DIR).patterns.map((p) => p.id));
    const suggested = sidecar.scenarioHints.flatMap((h) => (h.suggestedMidiPatternId === undefined ? [] : [h.suggestedMidiPatternId]));
    expect(suggested.length).toBeGreaterThan(0);
    for (const id of suggested) expect(patternIds.has(id), id).toBe(true);
    for (const hint of sidecar.scenarioHints) expect(hint.relatedFeatureIds.length, hint.id).toBeGreaterThanOrEqual(1);
  });

  it("Profundum's list: every pronunciation term occurs in the sidecar or the manual, and no two are equal in lower case", () => {
    const { pronunciation = [], ...rest } = sidecar;
    expect(pronunciation.length).toBeGreaterThanOrEqual(1);
    const texts = [JSON.stringify(rest), fs.readFileSync(MANUAL, 'utf8')];
    for (const { term } of pronunciation) {
      // A whole word, so that "Env" is not found inside "Envelope".
      const word = new RegExp(`(?<![A-Za-z0-9])${term.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}(?![A-Za-z0-9])`);
      expect(texts.some((text) => word.test(text)), term).toBe(true);
    }
    expect(new Set(pronunciation.map((e) => e.term.toLowerCase())).size).toBe(pronunciation.length);
  });

  it('identifiers are unique across kinds and every reference resolves (FR-011, FR-032)', () => {
    // The dump facts are placeholders here (the generator takes them from the plugin, FR-023); the rules read only the
    // sidecar's identifiers and relations, so the checks are the generator's own.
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
    const view: AuthoringView = {
      plugin: { id: sidecar.plugin.id, name: 'Profundum', vendor: 'Krate Audio', version: '0.0.0' },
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
      patterns: loadPatterns(DEFAULT_PATTERN_DIR).patterns,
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
