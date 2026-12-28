// The example fixture tree and the shared demo-file test helper (specs/krate-demo-phase7/tasks.md T003, corrections 8,
// 9 and 12; plan sections 3.19 and 7.2 "default context"): the example snapshot, its build, the four presentation
// schema fixtures, and the helper every later gate file uses. The richer pair of presentation documents in
// `example/presentation/` is specs/krate-demo-phase12/tasks.md T022 (plan section 4.4).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject } from 'ajv/dist/2020.js';
import { describe, expect, it } from 'vitest';

import { validateSnapshotShape } from '../../src/metadata/schemas.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import {
  DEMO_FILES_DIR,
  EXAMPLE_DIR,
  RULES_DIR,
  demoBytes,
  exampleContext,
  examplePluginBuild,
  exampleSnapshot,
  exampleSnapshotSha256,
  listRuleFixtureDirs,
  loadRuleFixture,
  oneSegmentFile,
  presentationContext,
  readFixtureJson,
} from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const CONTRACTS_DIR = fileURLToPath(new URL('../../contracts/', import.meta.url));
const SNAPSHOT_FILE = path.join(EXAMPLE_DIR, 'plugin-metadata.json');

function readJson(file: string): unknown {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function record(value: unknown): Record<string, unknown> {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error('not an object');
  return value as Record<string, unknown>;
}

function schemaAt(file: string): AnySchemaObject {
  return record(readJson(path.join(CONTRACTS_DIR, file)));
}

describe('the example snapshot', () => {
  it('the example snapshot is schema-valid', () => {
    expect(validateSnapshotShape(readJson(SNAPSHOT_FILE))).toEqual([]);
    expect(() => readSnapshot(SNAPSHOT_FILE)).not.toThrow();
  });

  it('the example snapshot declares what the fixtures rely on', () => {
    const snapshot = readSnapshot(SNAPSHOT_FILE);
    expect(snapshot.plugin.id).toBe('example_synth');
    expect(snapshot.plugin.version).toBe('1.2.0.0');
    expect(snapshot.build.pluginVersion).toBe('1.2.0.0');
    const { authoring, adapter } = snapshot;
    expect(authoring.plugin.id).toBe('example_synth');
    expect(authoring.plugin.version).toBe('1.2.0.0');

    const byId = new Map(authoring.parameters.map((p) => [p.id, p]));
    expect([...byId.keys()].sort()).toEqual(
      ['amp.level', 'env.attack', 'filter.cutoff', 'filter.resonance', 'meter.level', 'osc.octave', 'osc.wave', 'voice.mode'],
    );
    for (const id of ['filter.cutoff', 'filter.resonance', 'amp.level', 'env.attack']) {
      const p = byId.get(id);
      expect(p?.type, id).toBe('continuous');
      expect(p?.isAutomatable, id).toBe(true);
      expect(p?.isReadOnly, id).toBe(false);
    }
    const wave = byId.get('osc.wave');
    expect(wave?.type).toBe('enumerated');
    expect(wave?.isAutomatable).toBe(true);
    expect(wave?.values?.map((v) => v.normalizedValue)).toEqual([0, 1 / 3, 2 / 3, 1]);
    expect(wave?.values?.every((v) => v.name !== '')).toBe(true);
    const octave = byId.get('osc.octave');
    expect(octave?.type).toBe('discrete');
    expect(octave?.stepCount).toBe(300);
    expect(octave?.values).toBeUndefined();
    expect(octave?.isAutomatable).toBe(true);
    const mode = byId.get('voice.mode');
    expect(mode?.type).toBe('enumerated');
    expect(mode?.isAutomatable).toBe(false);
    expect(byId.get('meter.level')?.isReadOnly).toBe(true);

    expect(authoring.presets).toHaveLength(2);
    expect(authoring.pages).toHaveLength(2);
    expect(authoring.features).toHaveLength(2);
    for (const f of authoring.features) expect(f.relatedParameterIds.length, f.id).toBeGreaterThan(0);
    expect(authoring.features.some((f) => ['filter.cutoff', 'filter.resonance'].every((id) => f.relatedParameterIds.includes(id))))
      .toBe(true);
    expect(authoring.scenarioHints).toHaveLength(1);
    expect(authoring.patterns).toHaveLength(2);
    expect(snapshot.patterns).toHaveLength(2);

    const mapped = adapter.parameters.map((p) => p.semanticId).sort();
    expect(mapped).toEqual([...byId.keys()].sort());
    expect(new Set(adapter.parameters.map((p) => p.vstId)).size).toBe(adapter.parameters.length);
  });

  it('plugin-build.json is schema-valid and names the snapshot build', () => {
    const ajv = new Ajv2020({ strict: true, allErrors: true });
    const validate = ajv.compile(schemaAt('project/plugin-build.schema.json'));
    const build = readJson(path.join(EXAMPLE_DIR, 'plugin-build.json'));
    expect(validate(build), JSON.stringify(validate.errors)).toBe(true);
    const snapshot = readSnapshot(SNAPSHOT_FILE);
    expect(record(build).pluginVersion).toBe(snapshot.build.pluginVersion);
    expect(record(build).bundleSha256).toBe(snapshot.build.bundleSha256);
  });
});

describe('the presentation fixtures', () => {
  const ajv = new Ajv2020({ strict: true, allErrors: true });
  const presentationDir = path.join(CONTRACTS_DIR, 'presentation');
  for (const name of fs.readdirSync(presentationDir).filter((n) => n.endsWith('.schema.json')).sort()) {
    ajv.addSchema(schemaAt(`presentation/${name}`));
  }
  const responseOf = (name: string) =>
    ajv.compile({ $ref: `${String(schemaAt(`presentation/${name}.schema.json`).$id)}#/$defs/response` });
  const validate = responseOf('get-presentation-schema');
  const fixture = (name: string): Record<string, unknown> => record(readJson(path.join(EXAMPLE_DIR, name)));

  it('the accepted and the other-plugin fixtures validate; major 2 and malformed do not', () => {
    for (const name of ['presentation-schema.json', 'presentation-schema-other-plugin.json']) {
      expect(validate(fixture(name)), `${name}: ${JSON.stringify(validate.errors)}`).toBe(true);
    }
    for (const name of ['presentation-schema-major2.json', 'presentation-schema-malformed.json']) {
      expect(validate(fixture(name)), name).toBe(false);
    }
  });

  it('presentation-schema.json declares the elements and the style the fixtures use', () => {
    const base = fixture('presentation-schema.json');
    expect(base.pluginId).toBe('example_synth');
    expect(base.highlightStyles).toContain('demo_focus');
    const elements = (base.elements as unknown[]).map(record);
    const tab = elements.find((e) => e.id === 'main.filter_tab');
    expect(tab?.type).toBe('tab');
    expect(tab?.actions).toEqual(['select']);
    expect(tab?.default).toEqual({ selected: true });
    const control = elements.find((e) => e.id === 'filter.cutoff_control');
    expect(control?.type).toBe('control');
    expect(control?.actions).toEqual(['highlight', 'clear_highlight']);
  });

  it('each variant differs from presentation-schema.json in one member only', () => {
    const base = fixture('presentation-schema.json');
    expect(fixture('presentation-schema-other-plugin.json')).toEqual({ ...base, pluginId: 'other_synth' });
    expect(fixture('presentation-schema-major2.json')).toEqual({
      ...base,
      apiVersion: { ...record(base.apiVersion), major: 2 },
    });
    const { elements: _dropped, ...withoutElements } = base;
    expect(_dropped).toBeDefined();
    expect(fixture('presentation-schema-malformed.json')).toEqual(withoutElements);
  });

  describe('the document pair in example/presentation/', () => {
    const schema = (): Record<string, unknown> => fixture('presentation/schema.json');
    const capabilities = (): Record<string, unknown> => fixture('presentation/capabilities.json');
    const elements = (): Record<string, unknown>[] => (schema().elements as unknown[]).map(record);
    const element = (id: string): Record<string, unknown> => {
      const found = elements().find((e) => e.id === id);
      if (found === undefined) throw new Error(`no element ${id}`);
      return found;
    };
    const oneOfType = (type: string): Record<string, unknown> => {
      const found = elements().filter((e) => e.type === type);
      expect(found, type).toHaveLength(1);
      return record(found[0]);
    };
    /** Nearest first; throws for a parent that is no element, and for a cycle. */
    const ancestors = (id: string): string[] => {
      const chain: string[] = [];
      const parentOf = (of: string): string | undefined => element(of).parent as string | undefined;
      for (let parent = parentOf(id); parent !== undefined; parent = parentOf(parent)) {
        if (chain.includes(parent)) throw new Error(`cycle at ${id}`);
        chain.push(parent);
      }
      return chain;
    };

    it('both documents validate, name the example plugin and agree with each other', () => {
      expect(validate(schema()), JSON.stringify(validate.errors)).toBe(true);
      const validateCapabilities = responseOf('get-presentation-capabilities');
      expect(validateCapabilities(capabilities()), JSON.stringify(validateCapabilities.errors)).toBe(true);
      expect(schema().pluginId).toBe('example_synth');
      for (const member of ['apiVersion', 'pluginId', 'capabilities', 'highlightStyles']) {
        expect(capabilities()[member], member).toEqual(schema()[member]);
      }
    });

    it('page.main (default) and page.filter are the top tabs, and pages of the example snapshot', () => {
      const top = elements().filter((e) => e.type === 'tab' && e.parent === undefined);
      expect(top.map((e) => e.id)).toEqual(['page.main', 'page.filter']);
      expect(element('page.main').default).toEqual({ selected: true });
      expect(element('page.filter').default).toBeUndefined();
      const pages = exampleSnapshot().authoring.pages.map((p) => p.id);
      for (const tab of top) expect(pages).toContain(tab.id);
    });

    it('main.filter_tab is nested in page.filter and holds filter.cutoff_control with its tooltip', () => {
      expect(element('main.filter_tab')).toMatchObject({
        type: 'tab',
        parent: 'page.filter',
        default: { selected: true },
      });
      expect(element('filter.cutoff_control').type).toBe('control');
      expect(ancestors('filter.cutoff_control')).toEqual(['main.filter_tab', 'page.filter']);
      expect(oneOfType('tooltip')).toMatchObject({
        id: 'filter.cutoff_control.tooltip',
        parent: 'filter.cutoff_control',
        actions: ['show_tooltip', 'hide_tooltip'],
      });
    });

    it('it has a popup, a collapsed panel with an element inside, and a scroll container with a region', () => {
      expect(oneOfType('popup').actions).toEqual(expect.arrayContaining(['open', 'close']));

      const panel = oneOfType('panel');
      expect(panel.default).toEqual({ expanded: false });
      expect(panel.actions).toEqual(expect.arrayContaining(['open', 'close', 'expand', 'collapse']));
      const inside = elements().filter((e) => e.parent === panel.id);
      expect(inside.length).toBeGreaterThan(0);
      expect(inside[0]?.actions).toContain('highlight');

      const region = oneOfType('region');
      expect(region.parent).toBe(oneOfType('scroll_container').id);
      expect(region.actions).toEqual(expect.arrayContaining(['scroll_to', 'highlight']));
    });

    it('identifiers are unique, every parent exists, and each tab group has one default', () => {
      const ids = elements().map((e) => String(e.id));
      expect(new Set(ids).size).toBe(ids.length);
      for (const id of ids) expect(() => ancestors(id), id).not.toThrow();
      const tabs = elements().filter((e) => e.type === 'tab');
      for (const parent of new Set(tabs.map((t) => t.parent))) {
        const group = tabs.filter((t) => t.parent === parent);
        const defaults = group.filter((t) => t.default !== undefined && record(t.default).selected === true);
        expect(defaults, String(parent)).toHaveLength(1);
      }
    });

    it('the elements offer all ten action types, and only declared ones', () => {
      const offered = new Set(elements().flatMap((e) => e.actions as string[]));
      expect(offered.size).toBe(10);
      expect([...offered].sort()).toEqual([...(schema().actionTypes as string[])].sort());
    });

    it('every relatedParameters entry is a parameter of the example snapshot', () => {
      const parameters = exampleSnapshot().authoring.parameters.map((p) => p.id);
      const related = elements().flatMap((e) => (e.relatedParameters ?? []) as string[]);
      expect(related).toContain('filter.cutoff');
      for (const id of related) expect(parameters).toContain(id);
    });

    it('the capabilities give state_restoration and a highlight limit that the default page can exceed', () => {
      expect(capabilities().capabilities).toContain('state_restoration');
      const limit = capabilities().maxHighlights as number;
      expect(limit).toBeGreaterThanOrEqual(1);
      // SC-035 needs one more highlight than the limit, all showing in the default view.
      const panel = String(oneOfType('panel').id);
      const showing = elements().filter((e) => {
        const chain = ancestors(String(e.id));
        return (e.actions as string[]).includes('highlight') && chain.includes('page.main') && !chain.includes(panel);
      });
      expect(showing.length).toBeGreaterThan(limit);
    });
  });
});

describe('the helper', () => {
  const temp = useTempDir('krate-demo-p7-');

  it('the default context is the example snapshot, its hash and its build', () => {
    const context = exampleContext();
    expect(context.snapshot).toEqual(readSnapshot(SNAPSHOT_FILE));
    expect(context.snapshotSha256).toBe(sha256Hex(fs.readFileSync(SNAPSHOT_FILE)));
    expect(exampleSnapshotSha256()).toBe(context.snapshotSha256);
    expect(exampleSnapshot()).toEqual(context.snapshot);
    expect(context.pluginBuild).toEqual(examplePluginBuild());
    expect(examplePluginBuild()).toEqual({
      pluginVersion: context.snapshot.build.pluginVersion,
      bundleSha256: context.snapshot.build.bundleSha256,
    });
    expect(Object.keys(context).sort()).toEqual(['pluginBuild', 'snapshot', 'snapshotSha256']);
    const rc = { sampleRate: 96000, blockSize: 128, channels: 'stereo' } as const;
    expect(exampleContext({ runConfiguration: rc }).runConfiguration).toBe(rc);
    expect(DEMO_FILES_DIR.endsWith(`demo-files${path.sep}`)).toBe(true);
    expect(RULES_DIR).toBe(path.join(DEMO_FILES_DIR, 'rules'));
    expect(readFixtureJson('example/plugin-build.json')).toEqual(readJson(path.join(EXAMPLE_DIR, 'plugin-build.json')));
  });

  it('presentationContext is the default context with both presentation documents', () => {
    const context = presentationContext();
    expect(context).toEqual({
      ...exampleContext(),
      presentationSchema: readFixtureJson('example/presentation/schema.json'),
      presentationCapabilities: readFixtureJson('example/presentation/capabilities.json'),
    });
    const other = { maxHighlights: 1 };
    const overridden = presentationContext({ presentationCapabilities: other });
    expect(overridden.presentationCapabilities).toBe(other);
    expect(overridden.presentationSchema).toEqual(context.presentationSchema);
  });

  it('oneSegmentFile builds one linked segment and narration entry', () => {
    const actions = [
      { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 },
      { type: 'wait', durationMs: 3000 },
    ];
    const file = oneSegmentFile(actions);
    expect(file.schemaVersion).toBe(1);
    expect(file.pluginId).toBe('example_synth');
    expect(file.pluginVersion).toBe('1.2.0.0');
    expect(file.targetDurationMs).toBe(3000);
    const segments = file.segments as Record<string, unknown>[];
    const narration = file.narration as Record<string, unknown>[];
    expect(segments).toHaveLength(1);
    expect(narration).toHaveLength(1);
    expect(segments[0]?.actions).toEqual(actions);
    expect(segments[0]?.narrationSegmentId).toBe(narration[0]?.id);
    expect(narration[0]?.demoSegmentId).toBe(segments[0]?.id);

    const merged = oneSegmentFile(actions, {
      targetDurationMs: 4000,
      segment: { title: 'Other' },
      narration: { text: 'Other text.' },
      top: { title: 'Other walkthrough' },
    });
    expect(merged.targetDurationMs).toBe(4000);
    expect(merged.title).toBe('Other walkthrough');
    expect((merged.segments as Record<string, unknown>[])[0]?.title).toBe('Other');
    expect((merged.segments as Record<string, unknown>[])[0]?.id).toBe('intro');
    expect((merged.narration as Record<string, unknown>[])[0]?.text).toBe('Other text.');
    expect((merged.narration as Record<string, unknown>[])[0]?.id).toBe('intro_voice');
  });

  it('demoBytes is the UTF-8 of the two-space JSON and a newline', () => {
    const doc = { a: 'é', b: [1, 2] };
    expect(demoBytes(doc)).toEqual(new TextEncoder().encode(`${JSON.stringify(doc, null, 2)}\n`));
  });

  it('loadRuleFixture applies the shared members, then the per-fixture section', () => {
    const root = path.join(temp.path, 'rules');
    const dir = path.join(root, 'some_rule');
    fs.mkdirSync(dir, { recursive: true });
    fs.mkdirSync(path.join(temp.path, 'shared'));
    fs.mkdirSync(path.join(root, 'bare_rule'));
    const schema = { pluginId: 'example_synth', marker: 1 };
    fs.writeFileSync(path.join(temp.path, 'shared', 'schema.json'), JSON.stringify(schema));
    const accept = 'accept bytes\r\n';
    fs.writeFileSync(path.join(dir, 'accept.json'), accept);
    fs.writeFileSync(path.join(dir, 'reject.json'), 'reject bytes');
    fs.writeFileSync(path.join(dir, 'expect.json'), JSON.stringify({ path: '/segments/0/actions/0' }));
    const shared = { sampleRate: 48000, blockSize: 256, channels: 'stereo' };
    const rejectRc = { sampleRate: 50000, blockSize: 256, channels: 'stereo' };
    fs.writeFileSync(
      path.join(dir, 'context.json'),
      JSON.stringify({
        presentationSchema: 'shared/schema.json',
        runConfiguration: shared,
        reject: { runConfiguration: rejectRc },
      }),
    );

    expect(listRuleFixtureDirs(root)).toEqual(['bare_rule', 'some_rule']);
    expect(listRuleFixtureDirs(path.join(temp.path, 'missing'))).toEqual([]);

    const loaded = loadRuleFixture('some_rule', root);
    expect(loaded.accept).toEqual(new TextEncoder().encode(accept));
    expect(loaded.reject).toEqual(new TextEncoder().encode('reject bytes'));
    expect(loaded.flagged).toBeUndefined();
    expect(loaded.expectPath).toBe('/segments/0/actions/0');
    expect(loaded.hasContext).toBe(true);
    expect(loaded.contextFor('accept')).toEqual({ presentationSchema: schema, runConfiguration: shared });
    expect(loaded.contextFor('reject')).toEqual({ presentationSchema: schema, runConfiguration: rejectRc });

    const bare = loadRuleFixture('bare_rule', root);
    expect(bare.hasContext).toBe(false);
    expect(bare.accept).toBeUndefined();
    expect(bare.expectPath).toBeUndefined();
    expect(bare.contextFor('accept')).toEqual({});
  });

  it('loadRuleFixture reads presentationCapabilities as a file name, like presentationSchema', () => {
    const root = path.join(temp.path, 'capabilities-rules');
    const dir = path.join(root, 'some_rule');
    fs.mkdirSync(dir, { recursive: true });
    const schema = { pluginId: 'example_synth', marker: 1 };
    const capabilities = { pluginId: 'example_synth', maxHighlights: 1 };
    fs.writeFileSync(path.join(temp.path, 'schema.json'), JSON.stringify(schema));
    fs.writeFileSync(path.join(temp.path, 'capabilities.json'), JSON.stringify(capabilities));
    fs.writeFileSync(
      path.join(dir, 'context.json'),
      JSON.stringify({ presentationSchema: 'schema.json', reject: { presentationCapabilities: 'capabilities.json' } }),
    );
    const loaded = loadRuleFixture('some_rule', root);
    expect(loaded.contextFor('accept')).toEqual({ presentationSchema: schema });
    expect(loaded.contextFor('reject')).toEqual({ presentationSchema: schema, presentationCapabilities: capabilities });
  });
});
