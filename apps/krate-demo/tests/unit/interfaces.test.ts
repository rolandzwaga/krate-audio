// The ten component interfaces: specs/krate-demo-phase4/spec.md FR-007, FR-009, FR-010 and SC-013; plan section 3.10
// and section 7 row "SC-013"; tasks.md T005. The type-level half is checked by `npm run typecheck` (tsc reads tests/).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, expectTypeOf, it } from 'vitest';

import type { AuthoringPackExporter } from '../../src/authoring/index.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import type { ExecutionEngine } from '../../src/engine/index.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type { MetadataProvider } from '../../src/metadata/index.ts';
import type { NarrationImporter } from '../../src/narration/index.ts';
import type { PresentationAdapter } from '../../src/presentation/index.ts';
import type { ProjectManager } from '../../src/project/index.ts';
import type { DemoFileValidator } from '../../src/validator/index.ts';
import type { VideoCompositor } from '../../src/assembly/index.ts';

const SRC_DIR = fileURLToPath(new URL('../../src', import.meta.url));

interface Expected {
  readonly dir: string;
  readonly name: string;
  readonly responsibility?: string; // the roadmap component table's wording (Krate-demo-roadmap.md:252-265)
  readonly phase?: string; // the owning phase, as the doc comment names it
}

// The test's own copy of plan section 3.10's table (never read from the code under test).
const NINE: readonly Expected[] = [
  { dir: 'metadata', name: 'MetadataProvider', responsibility: 'supply authoritative parameter and UI / page information', phase: 'Phase 6' },
  { dir: 'validator', name: 'DemoFileValidator', responsibility: 'reject invalid or unsupported instructions', phase: 'Phase 7' },
  { dir: 'engine', name: 'ExecutionEngine', responsibility: 'execute validated actions deterministically', phase: 'Phase 10' },
  { dir: 'host', name: 'HostAdapter', responsibility: 'load the plugin, set parameters, send MIDI, manage state', phase: 'Phase 5' },
  { dir: 'presentation', name: 'PresentationAdapter', responsibility: 'handle visual-only host / plugin presentation actions', phase: 'Phases 5' },
  { dir: 'capture', name: 'CaptureController', responsibility: 'record plugin video and audio', phase: 'Phase 9' },
  { dir: 'narration', name: 'NarrationImporter', responsibility: 'import the supplied voice audio and fit it to the timeline', phase: 'Phase 14' },
  { dir: 'assembly', name: 'VideoCompositor', responsibility: 'synchronise and assemble assets', phase: 'Phase 15' },
  { dir: 'authoring', name: 'AuthoringPackExporter', responsibility: "give the file's author the format specification and the valid names", phase: 'Phase 8' },
];

const TEN: readonly Expected[] = [...NINE, { dir: 'project', name: 'ProjectManager' }];
const MARKER_ONLY = NINE.filter(
  (e) => !['host', 'presentation', 'metadata', 'validator', 'engine', 'authoring', 'capture', 'narration'].includes(e.dir),
);

function readEntry(dir: string): string {
  return fs.readFileSync(path.join(SRC_DIR, dir, 'index.ts'), 'utf8');
}

/** The doc comment directly above `export interface <name>`, its `*` margins removed and whitespace collapsed. */
function docCommentOf(text: string, name: string): string | undefined {
  const match = new RegExp(String.raw`\/\*\*([\s\S]*?)\*\/\s*export interface ` + name + String.raw`\b`).exec(text);
  const body = match?.[1];
  if (body === undefined) return undefined;
  return body.replace(/^\s*\*/gm, ' ').replace(/\s+/g, ' ').trim();
}

describe('SC-013 interfaces', () => {
  it.each(TEN.map((e) => [e.name, e.dir] as const))('each interface is exported from its entry module: %s in src/%s', (name, dir) => {
    expect(readEntry(dir)).toMatch(new RegExp(String.raw`^export interface ` + name + String.raw`\b`, 'm'));
  });

  it.each(MARKER_ONLY.map((e) => [e.name, e.dir] as const))('%s is the only export of src/%s/index.ts', (_name, dir) => {
    const exports = readEntry(dir).match(/^export\b/gm) ?? [];
    expect(exports).toHaveLength(1);
  });

  it.each(NINE)('the doc comment of $name names its responsibility and its phase', (expected) => {
    const comment = docCommentOf(readEntry(expected.dir), expected.name);
    expect(comment).toBeDefined();
    const lower = (comment ?? '').toLowerCase();
    expect(lower).toContain((expected.responsibility ?? '').toLowerCase());
    expect(comment).toContain(expected.phase ?? '');
    // Phase 6 built the metadata provider and Phase 7 the validator: their comments describe the built component
    // (krate-demo-phase6 tasks.md T002, krate-demo-phase7 tasks.md T002), and Phase 8 the authoring pack exporter
    // (krate-demo-phase8 tasks.md T002), and Phase 9 the capture controller (krate-demo-phase9 tasks.md T002), and
    // Phase 10 builds the engine (krate-demo-phase10 tasks.md T002, correction 4), and Phase 14 the narration importer
    // (krate-demo-phase14 tasks.md T002, correction 2).
    if (!['metadata', 'validator', 'authoring', 'capture', 'engine', 'narration'].includes(expected.dir)) {
      expect(lower).toContain('defines its operations');
    }
  });

  it('the marker-only interfaces have exactly the component member', () => {
    expectTypeOf<keyof MetadataProvider>().toEqualTypeOf<
      'component' | 'generate' | 'readSnapshot' | 'adapterMaps' | 'authoringView' | 'diff' | 'loadPatterns'
    >();
    expectTypeOf<MetadataProvider['component']>().toEqualTypeOf<'metadata'>();
    expectTypeOf<keyof DemoFileValidator>().toEqualTypeOf<'component' | 'validate' | 'renderText' | 'tables'>();
    expectTypeOf<DemoFileValidator['component']>().toEqualTypeOf<'validator'>();
    expectTypeOf<keyof ExecutionEngine>().toEqualTypeOf<
      'component' | 'compile' | 'run' | 'pause' | 'continue' | 'abort' | 'onEvent'
    >();
    expectTypeOf<ExecutionEngine['component']>().toEqualTypeOf<'engine'>();
    expectTypeOf<HostAdapter['component']>().toEqualTypeOf<'host'>();
    expectTypeOf<PresentationAdapter['component']>().toEqualTypeOf<'presentation'>();
    expectTypeOf<keyof CaptureController>().toEqualTypeOf<
      'component' | 'preflight' | 'start' | 'finish' | 'abort' | 'status' | 'onEvent'
    >();
    expectTypeOf<CaptureController['component']>().toEqualTypeOf<'capture'>();
    expectTypeOf<keyof NarrationImporter>().toEqualTypeOf<
      'component' | 'writeScript' | 'importVoice' | 'voiceTimings' | 'planHolds' | 'segmentResult' | 'fit'
      | 'buildNarrationTrack' | 'readiness'
    >();
    expectTypeOf<NarrationImporter['component']>().toEqualTypeOf<'narration'>();
    expectTypeOf<keyof VideoCompositor>().toEqualTypeOf<'component'>();
    expectTypeOf<VideoCompositor['component']>().toEqualTypeOf<'assembly'>();
    expectTypeOf<keyof AuthoringPackExporter>().toEqualTypeOf<'component' | 'buildPack' | 'exportPack'>();
    expectTypeOf<AuthoringPackExporter['component']>().toEqualTypeOf<'authoring'>();
    // ProjectManager is the tenth and the complete one (its members are SC-031's case).
    expectTypeOf<ProjectManager>().not.toBeNever();
  });
});
