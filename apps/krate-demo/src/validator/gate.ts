// The only gate (specs/krate-demo-phase7/plan.md section 3.14, PD19; spec DS17, FR-021, FR-050, FR-055):
// `validateDemo` judges the bytes against the context and, only when the report is valid, issues a deep-frozen
// `ValidatedDemo` bound to the file's hash. Only this module can issue one: the WeakSet below and its `add` never leave
// the module.

import type { Snapshot } from '../metadata/types.ts';
import { canonicalJson } from '../project/canonical.ts';
import { sha256Hex } from '../project/hash.ts';
import { indexCatalog } from './catalog.ts';
import { finding } from './findings.ts';
import type { Finding, ReviewItem } from './findings.ts';
import { DEFAULT_RUN_CONFIGURATION, HOST_PROFILE } from './host-profile.ts';
import type { HostProfile, PluginFacts, RunConfiguration } from './host-profile.ts';
import { LIMITS } from './limits.ts';
import { presentationIntake } from './presentation-intake.ts';
import type { AcceptedPresentationSchema, PresentationSchemaIdentity } from './presentation-intake.ts';
import { qualityFindings } from './quality.ts';
import { buildReport, outlineOf } from './report.ts';
import type { OutlineSegment, ValidationReport } from './report.ts';
import { schemaFindings } from './schema-findings.ts';
import { semanticFindings } from './semantic.ts';
import type { ResolvedContext } from './semantic-input.ts';
import { releaseModel } from './timeline.ts';
import type { ResolvedSegment } from './timeline.ts';
import type { DemoFile } from './types.ts';

export type { PresentationSchemaIdentity } from './presentation-intake.ts';

declare const validatedBrand: unique symbol;

export interface ValidatedDemo {
  readonly [validatedBrand]: true;
  readonly demoSha256: string; readonly snapshotSha256: string; readonly runConfiguration: RunConfiguration;
  readonly pluginFacts: PluginFacts | undefined; readonly document: DemoFile; readonly snapshot: Snapshot;
  readonly presentationSchema: PresentationSchemaIdentity | undefined; // PD19: a supplied, accepted schema's identity
  /**
   * The accepted schema and what the capabilities add; without them `maxHighlights` is null and `capabilities` are the
   * schema's own (specs/krate-demo-phase12/plan.md section 3.8). Undefined without an accepted schema.
   */
  readonly presentation: { readonly schema: AcceptedPresentationSchema; readonly maxHighlights: number | null;
    readonly capabilities: readonly string[] } | undefined;
}

export interface ValidationContext {
  readonly snapshot: Snapshot; readonly snapshotSha256: string;
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly hostProfile?: HostProfile; readonly runConfiguration?: RunConfiguration;
  readonly presentationSchema?: unknown; readonly pluginFacts?: PluginFacts;
  /** The plugin's capabilities document, which belongs to `presentationSchema`; not read without one. */
  readonly presentationCapabilities?: unknown;
}

export interface ValidationResult { readonly report: ValidationReport; readonly validated?: ValidatedDemo }

/** Every ValidatedDemo this module issued. */
const issued = new WeakSet<object>();

/** The only supported `schemaVersion` (FR-021 step 3). */
const SCHEMA_VERSION = 1;

type Condition = ValidationReport['conditionsNotChecked'][number];

/** A deep copy through JSON: every member the gate binds is plain JSON data. */
function jsonCopy<T>(value: T): T {
  return JSON.parse(JSON.stringify(value)) as T;
}

/** Freezes `value` and every object and array it reaches; returns it. */
function deepFreeze<T>(value: T): T {
  if (typeof value === 'object' && value !== null && !Object.isFrozen(value)) {
    Object.freeze(value);
    for (const member of Object.values(value)) deepFreeze(member);
  }
  return value;
}

function isPlainObject(value: unknown): value is Readonly<Record<string, unknown>> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** FR-029: the plugin rules without `pluginFacts`, and `release_tail` without a finite tail (DS4 "Sounding"). */
function conditionsNotChecked(context: ResolvedContext): Condition[] {
  const out: Condition[] = [];
  if (context.pluginFacts === undefined) out.push('plugin_has_no_audio_output', 'plugin_has_no_event_input');
  if (!context.release.fromPluginTail) out.push('release_tail');
  return out;
}

/** The context with its defaults, the presentation intake (PD19) and the release model, over copies of the caller's. */
function resolveContext(context: ValidationContext): ResolvedContext {
  const runConfiguration = jsonCopy(context.runConfiguration ?? DEFAULT_RUN_CONFIGURATION);
  const pluginFacts = context.pluginFacts === undefined ? undefined : jsonCopy(context.pluginFacts);
  return {
    snapshot: context.snapshot,
    snapshotSha256: context.snapshotSha256,
    pluginBuild: { pluginVersion: context.pluginBuild.pluginVersion, bundleSha256: context.pluginBuild.bundleSha256 },
    hostProfile: context.hostProfile ?? HOST_PROFILE,
    runConfiguration,
    presentation: presentationIntake(context.presentationSchema, context.snapshot.plugin.id, context.presentationCapabilities),
    ...(pluginFacts === undefined ? {} : { pluginFacts }),
    release: releaseModel(runConfiguration, pluginFacts),
  };
}

/** FR-021 steps 1 to 3: the findings that stop every later step, or the parsed document. */
function intake(bytes: Uint8Array): { readonly stop: Finding } | { readonly doc: unknown } {
  if (bytes.length > LIMITS.fileBytesMax) {
    return {
      stop: finding('file_too_large', '', {
        allowed: { min: 0, max: LIMITS.fileBytesMax },
        message: `The file is ${String(bytes.length)} bytes; at most ${String(LIMITS.fileBytesMax)} bytes are read. Nothing else was checked.`,
      }),
    };
  }

  // The fatal decoder with the default ignoreBOM false consumes a leading UTF-8 byte order mark (WHATWG Encoding,
  // https://encoding.spec.whatwg.org/#interface-textdecoder), the decoder of src/project/parts.ts:12.
  let text: string;
  try {
    text = new TextDecoder('utf-8', { fatal: true }).decode(bytes);
  } catch {
    return {
      stop: finding('not_json', '', {
        allowed: { description: 'one JSON value in UTF-8' },
        message: 'The file is not valid UTF-8. Nothing else was checked.',
        fixHint: 'Save the file as UTF-8 (without a byte order mark); UTF-16 is not accepted.',
      }),
    };
  }
  let doc: unknown;
  try {
    doc = JSON.parse(text);
  } catch (e) {
    return {
      stop: finding('not_json', '', {
        allowed: { description: 'one JSON value in UTF-8' },
        message: e instanceof Error ? e.message : String(e),
        fixHint: 'Fix the JSON syntax at the position named.',
      }),
    };
  }

  // The version alone: an object whose `schemaVersion` is present and not the number 1. An absent one is the schema's.
  if (isPlainObject(doc) && Object.hasOwn(doc, 'schemaVersion') && doc.schemaVersion !== SCHEMA_VERSION) {
    const found: unknown = doc.schemaVersion;
    return {
      stop: finding('schema_version_unsupported', '/schemaVersion', {
        value: found,
        allowed: { values: [SCHEMA_VERSION] },
        message: `"schemaVersion" is ${canonicalJson(found)}, but this validator reads only schemaVersion ${String(SCHEMA_VERSION)}. Nothing else was checked.`,
      }),
    };
  }
  return { doc };
}

/** FR-021 steps 4 and 5, the quality phase and the outline, over a parsed document of the supported version. */
function judge(doc: unknown, context: ResolvedContext): {
  readonly findings: readonly Finding[]; readonly reviewItems: readonly ReviewItem[]; readonly outline: readonly OutlineSegment[];
} {
  const schema = schemaFindings(doc);
  // PD8: an element is checked only when no schema finding is at or below its pointer.
  const valid = (ptr: string): boolean => !schema.invalidPointers.some((p) => p === ptr || p.startsWith(`${ptr}/`));
  const file = doc as DemoFile;
  const catalog = indexCatalog(context.snapshot);
  const semantic = semanticFindings({ doc: file, catalog, context, valid });
  // A root that is not an object has no segment and no narration to read; the schema has said so.
  const segments: readonly ResolvedSegment[] = isPlainObject(doc) ? semantic.segments : [];
  const quality = isPlainObject(doc) ? qualityFindings(file, segments, catalog) : [];
  return {
    findings: [...schema.findings, ...semantic.findings, ...quality],
    reviewItems: semantic.reviewItems,
    outline: outlineOf(file, segments, valid),
  };
}

export function validateDemo(bytes: Uint8Array, context: ValidationContext): ValidationResult {
  const resolved = resolveContext(context);
  const read = intake(bytes);
  const judged = 'stop' in read ? { findings: [read.stop], reviewItems: [], outline: [] } : judge(read.doc, resolved);
  const presentation = resolved.presentation.status === 'accepted' ? resolved.presentation : undefined;

  const report = buildReport({
    demoFile: { sha256: sha256Hex(bytes), bytes: bytes.length },
    snapshot: { sha256: resolved.snapshotSha256, pluginId: context.snapshot.plugin.id, pluginVersion: context.snapshot.plugin.version },
    pluginBuild: resolved.pluginBuild,
    ...(presentation === undefined ? {} : { presentationSchema: presentation.identity }),
    limits: LIMITS,
    runConfiguration: resolved.runConfiguration,
    outline: judged.outline,
    allFindings: judged.findings,
    reviewItems: judged.reviewItems,
    conditionsNotChecked: conditionsNotChecked(resolved),
  });
  if (!report.valid) return { report };

  // Every bound member is a copy taken here and deep-frozen, so nothing the caller still holds changes what was
  // validated (plan 3.14). The document is parsed again from the same bytes, so the report's values stay unfrozen.
  const validated = deepFreeze({
    demoSha256: report.demoFile.sha256,
    snapshotSha256: resolved.snapshotSha256,
    runConfiguration: jsonCopy(resolved.runConfiguration),
    pluginFacts: resolved.pluginFacts === undefined ? undefined : jsonCopy(resolved.pluginFacts),
    document: JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes)) as DemoFile,
    snapshot: JSON.parse(canonicalJson(context.snapshot)) as Snapshot,
    presentationSchema: presentation === undefined ? undefined : jsonCopy(presentation.identity),
    presentation: presentation === undefined
      ? undefined
      : jsonCopy({
        schema: presentation.schema, maxHighlights: presentation.maxHighlights, capabilities: presentation.capabilities,
      }),
  }) as ValidatedDemo;
  issued.add(validated);
  return { report, validated };
}

/** The module-private WeakSet's has(). */
export function isIssued(value: unknown): value is ValidatedDemo {
  return typeof value === 'object' && value !== null && issued.has(value);
}
