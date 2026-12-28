// The authoring pack of a plugin with a presentation schema (specs/krate-demo-phase12/tasks.md T060; plan section 3.9;
// spec FR-030 to FR-034, SC-012): the catalog's elements, highlight styles and limit from the fixture plugin's committed
// snapshot, the examples under tests/fixtures/authoring/examples/fixture/, and the pack of the same plugin without a
// schema. The fixture plugin has no preset while the catalog always marks `load_preset` supported, so no pack of the
// snapshot as it is can cover that kind: the packs here come from the snapshot with one preset added, `preset.init`.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { describe, expect, it } from 'vitest';

import { buildPack } from '../../src/authoring/build-pack.ts';
import type { PackFile } from '../../src/authoring/build-pack.ts';
import type { AuthoringCatalog } from '../../src/authoring/catalog.ts';
import { validateCatalogShape } from '../../src/authoring/catalog-schema.ts';
import { checkCatalogComplete } from '../../src/authoring/complete.ts';
import { exportPackCommand } from '../../src/cli/export-pack.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { tables } from '../../src/validator/tables.ts';
import { AUTHORING_EXAMPLES_DIR } from '../helpers/authoring-fixtures.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-authoring-');

const TREE = path.join(AUTHORING_EXAMPLES_DIR, 'fixture');
const NAMES = fs.readdirSync(TREE).sort();
/** Any hash: buildPack copies it into the catalog and the validation context. */
const SNAPSHOT_SHA256 = 'ab'.repeat(32);
const NO_SCHEMA_LINE = 'the snapshot has no presentation schema: the pack lists no element and no presentation example';

/** The committed snapshot of the fixture plugin (T040). */
const committed = readSnapshot(path.join(DEMO_FILES_DIR, 'fixture-reference', 'plugin-metadata.json'));
if (committed.presentation === undefined) throw new Error('the committed fixture snapshot has no presentation schema');
const { schema, capabilities } = committed.presentation;

/** The committed snapshot with the preset that `action-load_preset.json` loads. */
const withPreset: Snapshot = {
  ...committed,
  authoring: { ...committed.authoring, presets: [{ id: 'preset.init', name: 'Init', category: 'Basic' }] },
  adapter: { ...committed.adapter, presets: [{ presetId: 'preset.init', path: 'C:/presets/Init.vstpreset', sha256: 'cd'.repeat(32) }] },
};

function withoutSchema(snapshot: Snapshot): Snapshot {
  const copy: { -readonly [K in keyof Snapshot]: Snapshot[K] } = { ...snapshot };
  delete copy.presentation;
  return copy;
}

const pluginBuildOf = (snapshot: Snapshot): { pluginVersion: string; bundleSha256: string } =>
  ({ pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 });

const packOf = (snapshot: Snapshot): readonly PackFile[] => buildPack({
  snapshot,
  snapshotSha256: SNAPSHOT_SHA256,
  pluginBuild: pluginBuildOf(snapshot),
  krateDemoVersion: '0.1.0',
  examplesRoot: AUTHORING_EXAMPLES_DIR,
});

function catalogOf(pack: readonly PackFile[]): AuthoringCatalog {
  const file = pack.find((f) => f.path === 'catalog.json');
  if (file === undefined) throw new Error('the pack has no catalog.json');
  return JSON.parse(new TextDecoder().decode(file.bytes)) as AuthoringCatalog;
}

const examplesOf = (pack: readonly PackFile[]): string[] =>
  pack.filter((f) => f.path.startsWith('examples/')).map((f) => f.path.slice('examples/'.length));

/** The example file name of each supported kind, written here independently of src/authoring/examples.ts. */
const supportedNames = (catalog: AuthoringCatalog): string[] =>
  catalog.actions.filter((a) => a.supported)
    .map((a) => (a.action === undefined ? `action-${a.type}.json` : `action-${a.type}-${a.action}.json`)).sort();

function reportOf(name: string, snapshot: Snapshot): ValidationReport {
  const context: ValidationContext = {
    snapshot,
    snapshotSha256: SNAPSHOT_SHA256,
    pluginBuild: pluginBuildOf(snapshot),
    presentationSchema: snapshot.presentation?.schema,
    presentationCapabilities: snapshot.presentation?.capabilities,
  };
  return validateDemo(new Uint8Array(fs.readFileSync(path.join(TREE, name))), context).report;
}

describe('FR-030 the catalog of a plugin with a presentation schema', () => {
  it('SC-012 every element of the schema is in the catalog, in its order, with its actions and defaults', () => {
    const catalog = catalogOf(packOf(withPreset));
    expect(schema.elements).toHaveLength(9);
    expect(catalog.elements).toEqual(schema.elements.map((e) => ({
      id: e.id,
      type: e.type,
      name: e.label,
      ...(e.description === undefined ? {} : { description: e.description }),
      ...(e.parent === undefined ? {} : { parent: e.parent }),
      actions: e.actions,
      relatedParameters: e.relatedParameters ?? [],
      ...(e.default === undefined ? {} : { default: e.default }),
    })));
    // Written out, so that a default lost on both sides cannot pass.
    expect(catalog.elements?.filter((e) => e.default !== undefined).map((e) => [e.id, e.default])).toEqual([
      ['main.controls_tab', { selected: true }],
      ['main.about_tab', { selected: false }],
      ['controls.tone_panel', { expanded: false }],
    ]);
  });

  it("the highlight styles and the limit are the capabilities'", () => {
    const catalog = catalogOf(packOf(withPreset));
    expect(catalog.highlightStyles).toEqual(capabilities.highlightStyles);
    expect(catalog.highlightStyles).toEqual(['demo_focus']);
    expect(catalog.maxHighlights).toBe(capabilities.maxHighlights);
    expect(catalog.maxHighlights).toBe(4);
  });

  it('the catalog matches its schema and the tables', () => {
    const catalog = catalogOf(packOf(withPreset));
    expect(validateCatalogShape(catalog)).toEqual([]);
    expect(checkCatalogComplete(catalog, tables(withPreset))).toEqual([]);
  });

  it('every action that an element offers, both element-less actions and select_page are supported', () => {
    const catalog = catalogOf(packOf(withPreset));
    const supported = catalog.actions.filter((a) => a.supported).map((a) => a.action ?? a.type);
    expect(supported).toEqual(expect.arrayContaining([
      ...schema.elements.flatMap((e) => e.actions), 'clear_all_highlights', 'reset_presentation_state', 'select_page',
    ]));
  });
});

describe('krate-demo-phase18 FR-015 the panels that cover an element', () => {
  const TONE_PANEL = 'controls.tone_panel';
  const ECHO_PANEL = 'controls.echo_panel';
  const MEMBER = 'coveredWhileExpanded';

  const presentation = withPreset.presentation;
  const panel = schema.elements.find((e) => e.id === TONE_PANEL);
  if (presentation === undefined || panel === undefined) throw new Error(`the committed fixture snapshot has no ${TONE_PANEL}`);

  /** The fixture's snapshot with a second panel, and with `coveredElements` when it is given. */
  const twoPanels = (coveredElements?: Snapshot['authoring']['coveredElements']): Snapshot => ({
    ...withPreset,
    authoring: { ...withPreset.authoring, ...(coveredElements === undefined ? {} : { coveredElements }) },
    presentation: {
      ...presentation,
      schema: { ...schema, elements: [...schema.elements, { ...panel, id: ECHO_PANEL, label: 'Echo' }] },
    },
  });

  // Not in ordinal order: the catalog sorts the panels whatever the order of the relation.
  const covered = twoPanels([
    { panelId: TONE_PANEL, elementIds: ['controls.mode_popup', 'controls.gain_control'] },
    { panelId: ECHO_PANEL, elementIds: ['controls.gain_control'] },
  ]);

  it('each named element has its panels in ordinal order; one inside it and one that is not covered have no member', () => {
    const elements = catalogOf(packOf(covered)).elements ?? [];
    expect(elements).toHaveLength(10);
    // The tooltip lies inside controls.gain_control: covered with it, but the relation does not name it (PD4).
    expect(elements.find((e) => e.id === 'controls.gain_control.tooltip')?.parent).toBe('controls.gain_control');
    expect(elements.filter((e) => MEMBER in e).map((e) => [e.id, e.coveredWhileExpanded])).toEqual([
      ['controls.mode_popup', [TONE_PANEL]],
      ['controls.gain_control', [ECHO_PANEL, TONE_PANEL]],
    ]);
  });

  it('the catalog matches its schema and the tables', () => {
    const catalog = catalogOf(packOf(covered));
    expect(validateCatalogShape(catalog)).toEqual([]);
    expect(checkCatalogComplete(catalog, tables(covered))).toEqual([]);
  });

  it('without a relation the catalog has the same bytes, less the member', () => {
    const textOf = (snapshot: Snapshot): string =>
      new TextDecoder().decode(packOf(snapshot).find((f) => f.path === 'catalog.json')?.bytes);
    const without = textOf(twoPanels());
    expect(without).not.toContain(MEMBER);
    expect(textOf(twoPanels([]))).toBe(without);

    const text = textOf(covered);
    expect(text).toContain(MEMBER);
    const stripped: unknown = JSON.parse(text, (key, value: unknown) => (key === MEMBER ? undefined : value));
    expect(`${JSON.stringify(stripped, null, 2)}\n`).toBe(without);
  });
});

describe('FR-033 the examples of a plugin with a presentation schema', () => {
  it.each(NAMES)('SC-012 %s validates with no error, warning or note', (name) => {
    const report = reportOf(name, withPreset);
    expect(
      { findings: report.findings, omittedFindings: report.omittedFindings, reviewItems: report.reviewItems },
      renderReportText(report),
    ).toEqual({ findings: [], omittedFindings: 0, reviewItems: [] });
  });

  it('against the committed snapshot as it is, only the preset of action-load_preset.json is unknown', () => {
    expect(committed.authoring.presets).toEqual([]);
    const refused = NAMES.filter((name) => reportOf(name, committed).findings.length > 0);
    expect(refused).toEqual(['action-load_preset.json']);
    const rules = reportOf('action-load_preset.json', committed).findings.map((f) => f.ruleId);
    expect(rules).toContain('unknown_preset');
    expect(rules.every((r) => r === 'unknown_preset' || r === 'unknown_reference'), rules.join(', ')).toBe(true);
  });

  it('SC-012 there is one per supported kind, and the pack holds every one of them', () => {
    const pack = packOf(withPreset);
    const names = supportedNames(catalogOf(pack));
    expect(names).toHaveLength(28);
    expect(NAMES.filter((n) => n.startsWith('action-'))).toEqual(names);
    expect(examplesOf(pack)).toEqual(NAMES);
    // No product plugin has a program: this is the only pack of a real plugin with such an example.
    expect(pack.map((f) => f.path)).toContain('examples/action-midi-program_change.json');
  });
});

describe('FR-030, FR-033 the pack of the same plugin without a presentation schema', () => {
  it('SC-012 elements is [], and the highlight styles and the limit are absent', () => {
    const catalog = catalogOf(packOf(withoutSchema(withPreset)));
    expect(catalog.elements).toEqual([]);
    expect('highlightStyles' in catalog).toBe(false);
    expect('maxHighlights' in catalog).toBe(false);
    expect(validateCatalogShape(catalog)).toEqual([]);
  });

  it('SC-012 no presentation example is exported; the others are, byte for byte', () => {
    const pack = packOf(withoutSchema(withPreset));
    expect(examplesOf(pack)).toEqual([...supportedNames(catalogOf(pack)), 'walkthrough.json']);
    expect(examplesOf(pack)).toHaveLength(16);
    for (const name of examplesOf(pack)) {
      const bytes = Buffer.from(pack.find((f) => f.path === `examples/${name}`)?.bytes ?? []);
      expect(bytes.equals(fs.readFileSync(path.join(TREE, name))), name).toBe(true);
      expect(bytes.toString('utf8'), name).not.toMatch(/"(?:presentation|select_page|pageId|panels)"/);
    }
  });
});

describe('FR-033 what export-pack says about the schema', () => {
  /** The stdout of `export-pack` over a project that holds `snapshot`, with the build version its examples name. */
  async function exported(snapshot: Snapshot): Promise<string> {
    const fix = await buildFixtureProject(temp.path, {
      record: 'none',
      snapshot: (s) => ({ ...snapshot, build: { ...s.build, pluginVersion: snapshot.build.pluginVersion } }),
    });
    fix.writeArtifact('plugin-build', undefined, `${JSON.stringify({ schemaVersion: 1, ...fix.snapshot().build }, null, 2)}\n`);
    await fix.record('plugin-build');
    await fix.record('plugin-metadata');
    let stdout = '';
    let stderr = '';
    const code = await exportPackCommand(['project', '--out', 'out'], {
      cwd: temp.path,
      env: fix.env,
      stdout: (t) => {
        stdout += t;
      },
      stderr: (t) => {
        stderr += t;
      },
    }, { examplesRoot: AUTHORING_EXAMPLES_DIR });
    expect([code, stderr]).toEqual([0, '']);
    return stdout;
  }

  it('SC-012 without a schema it prints one line that says so', async () => {
    const lines = (await exported(withoutSchema(withPreset))).split('\n');
    expect(lines.filter((l) => l === NO_SCHEMA_LINE)).toHaveLength(1);
    expect(lines.filter((l) => l.includes('presentation'))).toHaveLength(1);
  });

  it('with a schema it does not, and lists the presentation examples', async () => {
    const stdout = await exported(withPreset);
    expect(stdout).not.toContain('no presentation schema');
    expect(stdout).toContain('file examples/action-presentation-select.json ');
  });
});
