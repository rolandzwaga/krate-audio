// SC-017: presentation actions move no sound (specs/krate-demo-phase12/spec.md FR-042, FR-044; tasks.md T071). Each demo
// file with presentation actions runs twice, as it is and without them, on the fake engine host with the scripted plugin,
// the scripted capture and vitest's fake timers. The items of all uploads, put back on the segment's clock, are equal.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

import { runSegmentWithRetries } from '../../src/engine/segment.ts';
import type { PresentationCapabilities, PresentationSchemaDocument } from '../../src/host/presentation-types.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { DEMO_FILES_DIR, EXAMPLE_DIR, exampleSnapshot, readFixtureJson } from '../helpers/demo-files.ts';
import { driveEngine, makeRunContext, prepareTestRun, useEngineHarness } from '../helpers/engine-run-context.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p12-schedule-');
const track = useEngineHarness();

interface Demo { readonly segments: readonly { readonly actions: readonly { readonly type: string }[] }[] }
interface Case {
  readonly demo: Demo; readonly snapshot: Snapshot; readonly schema: PresentationSchemaDocument;
  readonly capabilities?: PresentationCapabilities;
}

const isPresentation = ({ type }: { readonly type: string }): boolean => type === 'presentation' || type === 'select_page';
const readJson = (file: string): unknown => JSON.parse(fs.readFileSync(file, 'utf8'));

/** The demo files of `example/`, each with the schema it was written for. */
const EXAMPLES: Readonly<Record<string, Pick<Case, 'schema' | 'capabilities'>>> = {
  'show-filter-cutoff.json': { schema: readFixtureJson('example/presentation-schema.json') as PresentationSchemaDocument },
  'spanning-actions.json': {
    schema: readFixtureJson('example/presentation/schema.json') as PresentationSchemaDocument,
    capabilities: readFixtureJson('example/presentation/capabilities.json') as PresentationCapabilities,
  },
};

/** A pack's walkthrough with the snapshot that holds its plugin's schema. */
function walkthrough(directory: string, snapshotFile: string): Case {
  const snapshot = readSnapshot(path.join(DEMO_FILES_DIR, snapshotFile));
  const { presentation } = snapshot;
  if (presentation === undefined) throw new Error(`${snapshotFile} has no presentation schema`);
  const file = fileURLToPath(new URL(`../../${directory}/walkthrough-presentation.json`, import.meta.url));
  return { demo: readJson(file) as Demo, snapshot, schema: presentation.schema, capabilities: presentation.capabilities };
}

const CASES: Readonly<Record<string, Case>> = {
  ...Object.fromEntries(Object.entries(EXAMPLES).map(([name, documents]) =>
    [name, { demo: readFixtureJson(`example/${name}`) as Demo, snapshot: exampleSnapshot(), ...documents }])),
  'the fixture plugin\'s walkthrough': walkthrough('tests/fixtures/authoring/examples/fixture', 'fixture-reference/plugin-metadata.json'),
  'the Profundum walkthrough': walkthrough('authoring/examples/profundum', 'profundum/plugin-metadata-presentation.json'),
};

/** Per segment, what was uploaded: each item with its value and its sample from the segment's start, and the pieces. */
async function uploadsOf({ demo, snapshot, schema, capabilities }: Case):
Promise<readonly { readonly items: readonly string[]; readonly pieces: number }[]> {
  const rc = track(await makeRunContext(fs.mkdtempSync(path.join(temp.path, 'run-')), { demo, snapshot, cfg: { retries: 0 },
    live: { presentationSchema: schema, ...(capabilities === undefined ? {} : { presentationCapabilities: capabilities }) },
    host: { presentation: { schema,
      ...(capabilities === undefined ? {} : { maxHighlights: capabilities.maxHighlights }) } } }));
  await prepareTestRun(rc);
  const out: { items: string[]; pieces: number }[] = [];
  for (const { index } of rc.ctx.compiled.segments) {
    const before = rc.host.sessions[0]?.uploads.length ?? 0;
    const result = await driveEngine(runSegmentWithRetries(rc.ctx, index));
    expect(result.failure).toBeUndefined();
    expect(result.outcome).toBe('completed');
    expect(rc.host.sessions).toHaveLength(1);
    const contentStart = result.attempts[0]?.log?.take?.contentStartSample ?? NaN;
    const uploads = rc.host.sessions[0]?.uploads.slice(before) ?? [];
    // Without `transition`: each upload numbers its own.
    const items = uploads.flatMap((u) => u.entries.map(({ sample, ...item }) =>
      `${String(Number(u.baseSample) + Number(sample) - contentStart).padStart(9, '0')} ${
        JSON.stringify({ ...item, transition: undefined })}`));
    out.push({ items: items.sort(), pieces: uploads.length });
  }
  return out;
}

const withoutPresentation = (demo: Demo): Demo =>
  ({ ...demo, segments: demo.segments.map((s) => ({ ...s, actions: s.actions.filter((a) => !isPresentation(a)) })) });

describe('SC-017 the same sound with and without the presentation actions', () => {
  it('every demo file of example/ that has some is compared', () => {
    const found = fs.readdirSync(EXAMPLE_DIR).filter((name) => {
      if (!name.endsWith('.json')) return false;
      const { segments } = readJson(path.join(EXAMPLE_DIR, name)) as Partial<Demo>;
      return segments?.some((s) => s.actions.some(isPresentation)) === true;
    });
    expect(found.sort()).toEqual(Object.keys(EXAMPLES).sort());
  });

  it.each(Object.keys(CASES))('%s', async (name) => {
    const given = CASES[name];
    if (given === undefined) throw new Error(`no case ${name}`);
    const stripped = withoutPresentation(given.demo);
    expect(stripped.segments.flatMap((s) => s.actions).length)
      .toBeLessThan(given.demo.segments.flatMap((s) => s.actions).length);
    const shown = await uploadsOf(given);
    const plain = await uploadsOf({ ...given, demo: stripped });
    expect(shown.map((s) => s.items)).toEqual(plain.map((s) => s.items));
    expect(shown.flatMap((s) => s.items).length).toBeGreaterThan(0);
    if (name === 'spanning-actions.json') {
      expect(shown.map((s) => s.pieces)).toEqual([4]);
      expect(plain.map((s) => s.pieces)).toEqual([1]);
    }
  });
});
