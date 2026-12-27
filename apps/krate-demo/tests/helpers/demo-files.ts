// The demo-file tests' shared inputs (specs/krate-demo-phase7/tasks.md T003, corrections 8 and 12; plan sections 3.19
// and 7.2 "default context"): the example snapshot and its build, the default validation context, a one-segment demo
// file builder, and the rule fixture reader. The exports are frozen after T003; a later task may correct a body, never
// a signature.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import type { Snapshot } from '../../src/metadata/types.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';

export const DEMO_FILES_DIR = fileURLToPath(new URL('../fixtures/demo-files/', import.meta.url));
export const EXAMPLE_DIR = path.join(DEMO_FILES_DIR, 'example');
export const RULES_DIR = path.join(DEMO_FILES_DIR, 'rules');

const SNAPSHOT_FILE = path.join(EXAMPLE_DIR, 'plugin-metadata.json');

function objectOf(value: unknown, what: string): Record<string, unknown> {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error(`${what} is not an object`);
  return value as Record<string, unknown>;
}

function stringOf(value: unknown, what: string): string {
  if (typeof value !== 'string') throw new Error(`${what} is not a string`);
  return value;
}

export function exampleSnapshot(): Snapshot {
  return readSnapshot(SNAPSHOT_FILE);
}

/** The SHA-256 of the snapshot file's bytes (`src/project/hash.ts` `sha256Hex`). */
export function exampleSnapshotSha256(): string {
  return sha256Hex(fs.readFileSync(SNAPSHOT_FILE));
}

export function examplePluginBuild(): { pluginVersion: string; bundleSha256: string } {
  const file = 'example/plugin-build.json';
  const build = objectOf(readFixtureJson(file), file);
  return {
    pluginVersion: stringOf(build.pluginVersion, `${file} pluginVersion`),
    bundleSha256: stringOf(build.bundleSha256, `${file} bundleSha256`),
  };
}

/** The default context: the example snapshot, its hash and its build; nothing else unless overridden. */
export function exampleContext(overrides?: Partial<ValidationContext>): ValidationContext {
  return {
    snapshot: exampleSnapshot(),
    snapshotSha256: exampleSnapshotSha256(),
    pluginBuild: examplePluginBuild(),
    ...overrides,
  };
}

/**
 * The default context with the presentation documents of `example/presentation/` (specs/krate-demo-phase12/tasks.md
 * T022): two pages with tabs, a popup, a tooltip, a collapsed panel and a scroll container.
 */
export function presentationContext(overrides?: Partial<ValidationContext>): ValidationContext {
  return exampleContext({
    presentationSchema: readFixtureJson('example/presentation/schema.json'),
    presentationCapabilities: readFixtureJson('example/presentation/capabilities.json'),
    ...overrides,
  });
}

/**
 * `presentationContext()` with a snapshot that says the open envelope panel covers the wave popup
 * (specs/krate-demo-phase18/plan.md section 3.6): the catalog of FORMAT.md's context illustration.
 */
export function coveredPresentationContext(): ValidationContext {
  const snapshot = exampleSnapshot();
  const coveredElements = [{ panelId: 'env.envelope_panel', elementIds: ['osc.wave_popup'] }];
  return presentationContext({ snapshot: { ...snapshot, authoring: { ...snapshot.authoring, coveredElements } } });
}

/** A JSON file below `tests/fixtures/demo-files/`, parsed. */
export function readFixtureJson(relative: string): unknown {
  return JSON.parse(fs.readFileSync(path.join(DEMO_FILES_DIR, relative), 'utf8'));
}

/** The bytes a demo file is written as: `JSON.stringify(doc, null, 2) + '\n'` in UTF-8. */
export function demoBytes(doc: unknown): Uint8Array {
  return new TextEncoder().encode(`${JSON.stringify(doc, null, 2)}\n`);
}

/** The sum of the `durationMs` of the `wait` actions. */
function waitTotal(actions: readonly unknown[]): number {
  let total = 0;
  for (const action of actions) {
    if (typeof action !== 'object' || action === null) continue;
    const { type, durationMs } = action as Record<string, unknown>;
    if (type === 'wait' && typeof durationMs === 'number') total += durationMs;
  }
  return total;
}

/**
 * A demo file of one segment holding `actions` and one narration entry, linked both ways. `targetDurationMs` is the
 * option, else the sum of the `wait` durations; `segment`, `narration` and `top` merge shallowly into the segment, the
 * narration entry and the top level.
 */
export function oneSegmentFile(
  actions: readonly unknown[],
  options?: {
    targetDurationMs?: number;
    segment?: Record<string, unknown>;
    narration?: Record<string, unknown>;
    top?: Record<string, unknown>;
  },
): Record<string, unknown> {
  return {
    schemaVersion: 1,
    pluginId: 'example_synth',
    pluginVersion: '1.2.0.0',
    title: 'Example walkthrough',
    targetDurationMs: options?.targetDurationMs ?? waitTotal(actions),
    segments: [
      {
        id: 'intro',
        title: 'Intro',
        purpose: 'Show the filter.',
        documentationReferences: [{ catalog: 'filter.cutoff' }],
        startTimeMs: 0,
        actions: [...actions],
        narrationSegmentId: 'intro_voice',
        ...options?.segment,
      },
    ],
    narration: [
      {
        id: 'intro_voice',
        demoSegmentId: 'intro',
        text: 'This is the filter.',
        estimatedDurationMs: 1000,
        references: [{ catalog: 'filter.cutoff' }],
        ...options?.narration,
      },
    ],
    ...options?.top,
  };
}

/** The rule fixture directory names below `root`, in ordinal order; none when `root` does not exist. */
export function listRuleFixtureDirs(root = RULES_DIR): string[] {
  if (!fs.existsSync(root)) return [];
  return fs
    .readdirSync(root, { withFileTypes: true })
    .filter((entry) => entry.isDirectory())
    .map((entry) => entry.name)
    .sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
}

type FixtureKind = 'accept' | 'reject' | 'flagged';

/** The context members that `context.json` gives as a file name. */
const DOCUMENT_MEMBERS = ['presentationSchema', 'presentationCapabilities'] as const;
const CONTEXT_MEMBERS = new Set<string>([...DOCUMENT_MEMBERS, 'pluginFacts', 'runConfiguration', 'pluginBuild']);
const SECTIONS = new Set<string>(['accept', 'reject', 'flagged']);

/**
 * One rule fixture directory (correction 8): the fixture bytes as written, `expect.json`'s `path`, and the context
 * for a fixture: `context.json`'s shared members, then that fixture's section over them. `presentationSchema` and
 * `presentationCapabilities` each name a file relative to the parent of `root` (`tests/fixtures/demo-files/` for the
 * default root) and are read and parsed.
 */
export function loadRuleFixture(
  ruleId: string,
  root = RULES_DIR,
): {
  accept?: Uint8Array;
  reject?: Uint8Array;
  flagged?: Uint8Array;
  expectPath?: string;
  hasContext: boolean;
  contextFor(kind: FixtureKind): Partial<ValidationContext>;
} {
  const dir = path.join(root, ruleId);
  const bytesOf = (name: string): Uint8Array | undefined => {
    const file = path.join(dir, name);
    return fs.existsSync(file) ? new Uint8Array(fs.readFileSync(file)) : undefined;
  };
  const jsonOf = (name: string): Record<string, unknown> | undefined => {
    const bytes = bytesOf(name);
    return bytes === undefined ? undefined : objectOf(JSON.parse(new TextDecoder().decode(bytes)), `${ruleId}/${name}`);
  };

  const expectJson = jsonOf('expect.json');
  const context = jsonOf('context.json');
  const contextFor = (kind: FixtureKind): Partial<ValidationContext> => {
    if (context === undefined) return {};
    const shared = Object.fromEntries(Object.entries(context).filter(([key]) => !SECTIONS.has(key)));
    const section = context[kind] === undefined ? {} : objectOf(context[kind], `${ruleId}/context.json ${kind}`);
    const merged: Record<string, unknown> = { ...shared, ...section };
    for (const key of Object.keys(merged)) {
      if (!CONTEXT_MEMBERS.has(key)) throw new Error(`${ruleId}/context.json: unknown member ${key}`);
    }
    for (const member of DOCUMENT_MEMBERS) {
      if (merged[member] === undefined) continue;
      const relative = stringOf(merged[member], `${ruleId}/context.json ${member}`);
      merged[member] = JSON.parse(fs.readFileSync(path.join(path.dirname(root), relative), 'utf8'));
    }
    return merged;
  };

  const result: ReturnType<typeof loadRuleFixture> = { hasContext: context !== undefined, contextFor };
  const accept = bytesOf('accept.json');
  const reject = bytesOf('reject.json');
  const flagged = bytesOf('flagged.json');
  if (accept !== undefined) result.accept = accept;
  if (reject !== undefined) result.reject = reject;
  if (flagged !== undefined) result.flagged = flagged;
  if (expectJson !== undefined) result.expectPath = stringOf(expectJson.path, `${ruleId}/expect.json path`);
  return result;
}
