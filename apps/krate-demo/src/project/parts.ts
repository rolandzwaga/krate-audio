// Demo-file parts, implied keys and provenance (plan §3.2.4; FR-040, FR-047, FR-101, PD13).

import { canonicalJson } from './canonical.ts';
import { sha256Hex } from './hash.ts';
import { isSafeKey, sameKeyOnDisk } from './keys.ts';

export type DemoDocument = { readonly readable: false } | { readonly readable: true; readonly value: unknown };

/** UTF-8 decode (invalid bytes throw), then JSON.parse; any throw reads as unreadable. */
export function readDemoDocument(bytes: Uint8Array): DemoDocument {
  try {
    return { readable: true, value: JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes)) as unknown };
  } catch {
    return { readable: false };
  }
}

/** 64 hex digits | 'absent' | 'unreadable' | 'version <n>' (a snapshot part only, Phase 6 PD5). */
export type PartFingerprint = string;

type JsonObject = Readonly<Record<string, unknown>>;

function isObject(value: unknown): value is JsonObject {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** The named members that are present; an absent member is left out, so absent and null differ (FR-047). */
function pick(source: JsonObject, names: readonly string[]): Record<string, unknown> {
  const out: Record<string, unknown> = {};
  for (const name of names) {
    if (Object.hasOwn(source, name)) out[name] = source[name];
  }
  return out;
}

/** A top-level value that is not an object reads as an object with every member absent. */
function topLevel(doc: { readonly value: unknown }): JsonObject {
  return isObject(doc.value) ? doc.value : {};
}

/** The first element of the array member that is an object whose id is the string `id`. */
function findById(top: JsonObject, member: string, id: string): JsonObject | undefined {
  const list = top[member];
  if (!Array.isArray(list)) return undefined;
  return (list as readonly unknown[]).find((e): e is JsonObject => isObject(e) && e.id === id);
}

/** `segments` with each object element reduced to the named members; anything else kept as it is. */
function mapSegments(top: JsonObject, names: readonly string[]): Record<string, unknown> {
  if (!Object.hasOwn(top, 'segments')) return {};
  const segments = top.segments;
  if (!Array.isArray(segments)) return { segments };
  return { segments: (segments as readonly unknown[]).map((e) => (isObject(e) ? pick(e, names) : e)) };
}

const KEYED_PARTS = ['segment-replay', 'narration-text'];
const UNKEYED_PARTS = ['narration', 'titles', 'timeline'];

/** part: 'segment-replay:<id>', 'narration-text:<id>', 'narration', 'titles' or 'timeline'. */
export function partFingerprint(doc: DemoDocument, part: string): PartFingerprint {
  const colon = part.indexOf(':');
  const name = colon < 0 ? part : part.slice(0, colon);
  const key = colon < 0 ? undefined : part.slice(colon + 1);
  const known = key === undefined ? UNKEYED_PARTS.includes(name) : KEYED_PARTS.includes(name);
  if (!known) throw new Error(`unknown demo-file part ${part}`);
  if (!doc.readable) return 'unreadable';

  const top = topLevel(doc);
  let value: Record<string, unknown>;
  if (key !== undefined) {
    const element = findById(top, name === 'segment-replay' ? 'segments' : 'narration', key);
    if (element === undefined) return 'absent';
    value = pick(element, name === 'segment-replay' ? ['id', 'entry', 'actions'] : ['text']);
  } else if (name === 'narration') {
    value = pick(top, ['narration']);
  } else if (name === 'titles') {
    value = { ...pick(top, ['title']), ...mapSegments(top, ['id', 'title']) };
  } else {
    value = mapSegments(top, ['id', 'startTimeMs']);
  }
  return sha256Hex(canonicalJson(value));
}

/** The snapshot version this build reads (Phase 6 FR-056: a version check where the snapshot is read). */
export const SNAPSHOT_SCHEMA_VERSION = 1;

/**
 * The snapshot's part (specs/krate-demo-phase6/plan.md PD5, DS9): `replay-map` is `{adapter, patterns}`. In order:
 * `unreadable` (not JSON), `absent` (a top level that is not an object), `version <n>` (a `schemaVersion` other than
 * the number 1, `<n>` in canonical JSON or `absent`; checked before any member is hashed), `absent` (no `adapter`),
 * else the SHA-256 of the canonical JSON of the two members. Only those three members are read.
 */
export function snapshotPartFingerprint(doc: DemoDocument, part: 'replay-map'): PartFingerprint {
  if ((part as string) !== 'replay-map') throw new Error(`unknown plugin-metadata part ${part}`);
  if (!doc.readable) return 'unreadable';
  if (!isObject(doc.value)) return 'absent';
  const top = doc.value;
  if (top.schemaVersion !== SNAPSHOT_SCHEMA_VERSION) {
    return `version ${Object.hasOwn(top, 'schemaVersion') ? canonicalJson(top.schemaVersion) : 'absent'}`;
  }
  if (!Object.hasOwn(top, 'adapter')) return 'absent';
  return sha256Hex(canonicalJson(pick(top, ['adapter', 'patterns'])));
}

/** The string ids of one array member that pass FR-019, in order, the first of case-equal ids only (PD13). */
function idsOf(top: JsonObject, member: string): string[] {
  const list = top[member];
  if (!Array.isArray(list)) return [];
  const keys: string[] = [];
  for (const element of list as readonly unknown[]) {
    if (!isObject(element)) continue;
    const id = element.id;
    if (typeof id !== 'string' || !isSafeKey(id)) continue;
    if (keys.some((k) => sameKeyOnDisk(k, id))) continue;
    keys.push(id);
  }
  return keys;
}

/** The keys the current demo.json implies (FR-101); nothing when it is unreadable or lacks the members. */
export function impliedKeys(doc: DemoDocument): {
  readonly demoSegments: readonly string[];
  readonly narrationSegments: readonly string[];
} {
  if (!doc.readable) return { demoSegments: [], narrationSegments: [] };
  const top = topLevel(doc);
  return { demoSegments: idsOf(top, 'segments'), narrationSegments: idsOf(top, 'narration') };
}

export type ProvenanceResult =
  | { readonly kind: 'none' }
  | { readonly kind: 'copy'; readonly provenance: Readonly<Record<string, unknown>> }
  | { readonly kind: 'out-of-bounds'; readonly bound: 'members' | 'depth' | 'size'; readonly detail: string };

// FR-040's three bounds and no other.
const MAX_MEMBERS = 32;
const MAX_DEPTH = 4;
const MAX_CANONICAL_BYTES = 16384;

/** The children of an array or object; a scalar has none. */
function childrenOf(value: unknown): readonly unknown[] {
  if (Array.isArray(value)) return value as readonly unknown[];
  return isObject(value) ? Object.values(value) : [];
}

/** The largest member count of any object in the tree (a loop, not a spread: an array may be long). */
function maxMembers(value: unknown): number {
  let most = isObject(value) ? Object.keys(value).length : 0;
  for (const child of childrenOf(value)) most = Math.max(most, maxMembers(child));
  return most;
}

/** Nesting depth: an object or array is one level plus its deepest child; a scalar adds none. */
function depthOf(value: unknown): number {
  if (!Array.isArray(value) && !isObject(value)) return 0;
  let deepest = 0;
  for (const child of childrenOf(value)) deepest = Math.max(deepest, depthOf(child));
  return 1 + deepest;
}

/** FR-040's bounds, checked members, then depth, then size; the result names the first bound exceeded. */
export function checkProvenanceBounds(value: Readonly<Record<string, unknown>>): ProvenanceResult {
  const members = maxMembers(value);
  if (members > MAX_MEMBERS) {
    return {
      kind: 'out-of-bounds',
      bound: 'members',
      detail: `an object holds ${String(members)} members, at most ${String(MAX_MEMBERS)}`,
    };
  }
  const depth = depthOf(value);
  if (depth > MAX_DEPTH) {
    return {
      kind: 'out-of-bounds',
      bound: 'depth',
      detail: `nesting depth ${String(depth)}, at most ${String(MAX_DEPTH)}`,
    };
  }
  const size = Buffer.byteLength(canonicalJson(value), 'utf8');
  if (size > MAX_CANONICAL_BYTES) {
    return {
      kind: 'out-of-bounds',
      bound: 'size',
      detail: `${String(size)} bytes as canonical JSON, at most ${String(MAX_CANONICAL_BYTES)}`,
    };
  }
  return { kind: 'copy', provenance: value };
}

/** A top-level provenance that is a non-array object, judged by FR-040's bounds; anything else is none. */
export function extractProvenance(doc: DemoDocument): ProvenanceResult {
  if (!doc.readable) return { kind: 'none' };
  const provenance = topLevel(doc).provenance;
  if (!isObject(provenance)) return { kind: 'none' };
  return checkProvenanceBounds(provenance);
}
