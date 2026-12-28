// The Profundum example of each new demo type (specs/krate-demo-phase22/spec.md FR-007, SC-004; plan.md section 7.2 row
// 004, correction C7): `authoring/examples/profundum/type-<demoType>.json` validates 0 / 0 / 0 against the snapshot with a
// presentation schema, its segments follow the steps of its section in AUTHORING.md, and it holds what its type asks for.
// One `describe` per type, so that `npx vitest run tests/unit/authoring-examples-types.test.ts -t "<demoType>"` judges one
// file. `tests/fixtures/authoring/feature-update-source.json` names the changelog entry that `feature_update` shows.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { DEMO_TYPES, IN_DEPTH_TYPES } from '../../src/validator/demo-types.ts';
import type { DemoType } from '../../src/validator/demo-types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { hasUsedNarrationWait, releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { ResolvedSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';

const EXAMPLES_DIR = fileURLToPath(new URL('../../authoring/examples/profundum/', import.meta.url));
const SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json');
const textOf = (relative: string): string => fs.readFileSync(fileURLToPath(new URL(relative, import.meta.url)), 'utf8');
const AUTHORING = textOf('../../authoring/AUTHORING.md');
const CHANGELOG = textOf('../../../../plugins/profundum/CHANGELOG.md');

const NEW_TYPES = DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough');

const snapshot = readSnapshot(SNAPSHOT_FILE);
if (snapshot.presentation === undefined) throw new Error('the snapshot has no presentation schema');
const context: ValidationContext = {
  snapshot,
  snapshotSha256: sha256Hex(fs.readFileSync(SNAPSHOT_FILE)),
  pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
  runConfiguration: DEFAULT_RUN_CONFIGURATION,
  presentationSchema: snapshot.presentation.schema,
  presentationCapabilities: snapshot.presentation.capabilities,
};
const { features } = snapshot.authoring;

// ---- readers ---------------------------------------------------------------------------------------------------------

/** The example's bytes; a missing file fails the case that asks for it. */
function bytesOf(type: DemoType): Uint8Array {
  const file = path.join(EXAMPLES_DIR, `type-${type}.json`);
  expect(fs.existsSync(file), `type-${type}.json exists`).toBe(true);
  return new Uint8Array(fs.readFileSync(file));
}

const demoOf = (type: DemoType): DemoFile => JSON.parse(new TextDecoder().decode(bytesOf(type))) as DemoFile;

function resolvedOf(type: DemoType): readonly ResolvedSegment[] {
  const catalog = indexCatalog(snapshot);
  const release = releaseModel(DEFAULT_RUN_CONFIGURATION, undefined);
  return demoOf(type).segments.map((segment, i) => resolveSegment(segment, i, catalog, release));
}

/** The step names of the type's section in AUTHORING.md: the name at the start of each numbered step. */
function stepsOf(type: DemoType): string[] {
  const section = AUTHORING.split(/^#{2,3} /m).find((part) => part.includes(`Declare it with \`demoType: "${type}"\``));
  if (section === undefined) throw new Error(`AUTHORING.md has no section of ${type}`);
  return [...section.matchAll(/^\d+\. `([a-z_]+)`/gm)].map((m) => m[1] ?? '');
}

/** Whether a segment belongs to a step: its ID is the step's name, or begins with it, as in `highlight_bass`. */
const isOfStep = (id: string, step: string): boolean => id === step || id.startsWith(`${step}_`);

/** The step of each segment, one entry for a run of segments of the same step; an ID of no step stands for itself. */
function stepOrder(ids: readonly string[], steps: readonly string[]): string[] {
  return ids.map((id) => steps.find((step) => isOfStep(id, step)) ?? id).filter((step, i, all) => step !== all[i - 1]);
}

/**
 * The IDs of the features that a spoken text names as the catalog writes them. A leading "The" may be lower case, and "&"
 * may be the word. The longest name goes first and is taken out, so "the Mass Dynamics" does not also name "The Mass".
 */
function featuresNamedIn(text: string): string[] {
  let rest = text;
  return [...features].sort((a, b) => b.name.length - a.name.length).filter(({ name }) => {
    const pattern = name.replace(/^The /, '[Tt]he ').replaceAll('&', '(?:&|and)').replaceAll(' ', '\\s+');
    const without = rest.replace(new RegExp(`\\b${pattern}\\b`, 'g'), '|');
    const named = without !== rest;
    rest = without;
    return named;
  }).map((f) => f.id);
}

/** A change of the plugin: an entry of its changelog, word for word, and the parameter or plugin preset that shows it. */
interface UpdateSource { readonly version: string; readonly sentence: string; readonly entry: string }

const SOURCE = JSON.parse(textOf('../fixtures/authoring/feature-update-source.json')) as UpdateSource;

/** The lines of the changelog below the heading of a version. */
function changelogOf(version: string): string[] {
  const lines = CHANGELOG.split(/\r?\n/);
  const start = lines.findIndex((line) => line.startsWith(`## [${version}]`));
  if (start < 0) return [];
  const next = lines.findIndex((line, i) => i > start && line.startsWith('## '));
  return lines.slice(start + 1, next < 0 ? undefined : next);
}

function isHigher(version: string, than: string): boolean {
  const [a, b] = [version, than].map((v) => v.split('.').map(Number));
  const at = [0, 1, 2, 3].find((i) => (a?.[i] ?? 0) !== (b?.[i] ?? 0));
  return at !== undefined && (a?.[at] ?? 0) > (b?.[at] ?? 0);
}

/** What is wrong with a source: one message per defect. */
function sourceProblems({ version, sentence, entry }: UpdateSource): string[] {
  const problems: string[] = [];
  if (isHigher(version, snapshot.build.pluginVersion)) problems.push(`${version} is higher than the snapshot's version`);
  if (!changelogOf(version).includes(`- ${sentence}`)) problems.push(`the sentence is not under ${version}`);
  if (![...snapshot.authoring.parameters, ...snapshot.authoring.presets].some((e) => e.id === entry)) {
    problems.push(`${entry} is no parameter and no plugin preset`);
  }
  return problems;
}

// ---- the content rules of single types -------------------------------------------------------------------------------

const OWN_CASES: Partial<Readonly<Record<DemoType, () => void>>> = {
  full_feature_walkthrough: () => {
    it('every feature of the catalog has its own segment or is named in the closing narration, none both', () => {
      const demo = demoOf('full_feature_walkthrough');
      const showing = demo.segments.filter((s) => (s.featureIds ?? []).length > 0);
      const shown = [...new Set(showing.flatMap((s) => s.featureIds ?? []))];
      const closing = demo.narration.filter((n) => isOfStep(n.demoSegmentId, 'closing')).map((n) => n.text).join(' ');
      expect([...shown, ...featuresNamedIn(closing)].sort()).toEqual(features.map((f) => f.id).sort());
      expect(showing.length, 'a segment for each feature shown').toBeGreaterThanOrEqual(shown.length);
    });

    it('the reader of feature names: "&" as a word, "the" in lower case, a name inside a longer one', () => {
      expect(featuresNamedIn('Left out are the Mass Dynamics, Shape and Character, and the Anchor. It has mass and motion.').sort())
        .toEqual(['feature.mass_dynamics', 'feature.shape_character', 'feature.the_anchor']);
    });
  },

  preset_showcase: () => {
    it('at least four different plugin presets', () => {
      const presets = demoOf('preset_showcase').segments.flatMap((s) => [
        ...(s.entry?.presetId === undefined ? [] : [s.entry.presetId]),
        ...s.actions.flatMap((a) => (a.type === 'load_preset' ? [a.presetId] : [])),
      ]);
      expect(new Set(presets).size).toBeGreaterThanOrEqual(4);
    });
  },

  feature_deep_dive: () => {
    it('the run lasts at most 150 000 ms', () => {
      const ends = resolvedOf('feature_deep_dive').map((s) => s.startTimeMs + s.durationMs);
      expect(Math.max(...ends)).toBeLessThanOrEqual(150_000);
    });
  },

  feature_update: () => {
    it('the example changes the parameter, or loads the plugin preset, of the changelog entry', () => {
      const used = demoOf('feature_update').segments.flatMap((s) => [
        s.entry?.presetId,
        ...s.actions.map((a) => {
          if (a.type === 'set_parameter' || a.type === 'sweep_parameter') return a.parameterId;
          return a.type === 'load_preset' ? a.presetId : undefined;
        }),
      ]);
      expect(used).toContain(SOURCE.entry);
    });

    it('the source is an entry of the changelog below its version, and the snapshot has what shows it', () => {
      expect(sourceProblems(SOURCE)).toEqual([]);
    });

    it.each<[string, Partial<UpdateSource>, string[]]>([
      ['a sentence that stands under another version', { version: '1.1.1' }, ['the sentence is not under 1.1.1']],
      ['a part of the sentence', { sentence: SOURCE.sentence.slice(0, 40) }, [`the sentence is not under ${SOURCE.version}`]],
      ['a version after the snapshot', { version: '1.1.4' },
        ["1.1.4 is higher than the snapshot's version", 'the sentence is not under 1.1.4']],
      ['an entry that the snapshot does not have', { entry: 'note.glide' }, ['note.glide is no parameter and no plugin preset']],
    ])('planted: %s', (_, plant, problems) => {
      expect(sourceProblems({ ...SOURCE, ...plant })).toEqual(problems);
    });
  },
};

// ---- cases -----------------------------------------------------------------------------------------------------------

for (const type of NEW_TYPES) {
  describe(type, () => {
    it('SC-004 the file exists, declares its type and validates with 0 errors, 0 warnings and 0 review items', () => {
      expect(demoOf(type).demoType).toBe(type);
      const { report } = validateDemo(bytesOf(type), context);
      expect(
        { findings: report.findings, omittedFindings: report.omittedFindings, reviewItems: report.reviewItems },
        renderReportText(report),
      ).toEqual({ findings: [], omittedFindings: 0, reviewItems: [] });
      expect(report.presentationSchema?.pluginId, 'the presentation schema was accepted').toBe('profundum');
    });

    it('the segments are named after the steps of its section in AUTHORING.md, in order, none left out', () => {
      const steps = stepsOf(type);
      expect(steps.length, 'the section has steps').toBeGreaterThan(0);
      expect(stepOrder(demoOf(type).segments.map((s) => s.id), steps)).toEqual(steps);
    });

    if (IN_DEPTH_TYPES.has(type)) {
      it('at least three segments talk, then listen: a narration wait with a note after it', () => {
        expect(resolvedOf(type).filter(hasUsedNarrationWait).length).toBeGreaterThanOrEqual(3);
      });
    }
    OWN_CASES[type]?.();
  });
}
