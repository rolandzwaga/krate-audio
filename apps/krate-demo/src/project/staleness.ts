// The staleness evaluation (plan §3.6; FR-043 to FR-049, FR-053 to FR-055, PD10). No file I/O: the caller supplies
// the content hashes (from hashFile, FR-053), the demo.json and the snapshot on disk now (Phase 6 PD6).

import { setFingerprint } from './canonical.ts';
import type { ArtifactState } from './index.ts';
import { PART_SOURCES, ruleOf } from './kinds.ts';
import type { ArtifactKind, KindRule, PartName } from './kinds.ts';
import type { ArtifactEntry, InputRecord, Manifest } from './manifest.ts';
import { partFingerprint, SNAPSHOT_SCHEMA_VERSION, snapshotPartFingerprint } from './parts.ts';
import type { DemoDocument } from './parts.ts';

export interface EntryVerdict {
  readonly state: ArtifactState;
  readonly reason?: string;
}

export interface EvaluationContext {
  readonly projectDir: string;
  readonly manifest: Manifest;
  readonly demo: DemoDocument | null; // the demo.json on disk now; null when absent
  readonly snapshot: DemoDocument | null; // metadata/plugin-metadata.json on disk now; null when absent (PD6)
  readonly hashes: ReadonlyMap<string, { sha256: string } | 'missing'>; // per entry id, from hashFile
}

type WholeRecord = Extract<InputRecord, { readonly sha256: string }>;
type SetRecord = Extract<InputRecord, { readonly set: true }>;
type PartRecord = Extract<InputRecord, { readonly part: string }>;

/** No file on disk: there are no bytes to read a part from, so every part reads as unreadable. */
const NO_DOCUMENT: DemoDocument = { readable: false };

const idOf = (kind: ArtifactKind, key: string | undefined): string => (key === undefined ? kind : `${kind}:${key}`);

const byKey = (a: ArtifactEntry, b: ArtifactEntry): number => {
  const ka = a.key ?? '';
  const kb = b.key ?? '';
  return ka < kb ? -1 : ka > kb ? 1 : 0;
};

function unkeyedEntry(manifest: Manifest, kind: ArtifactKind): ArtifactEntry | undefined {
  return manifest.artifacts.find((e) => e.kind === kind && e.key === undefined);
}

function notCurrent(id: string, verdict: EntryVerdict): string | undefined {
  return verdict.state === 'current' ? undefined : `${id} ${verdict.state}`;
}

function wholeProblem(
  kind: ArtifactKind,
  recorded: readonly InputRecord[] | null,
  ctx: EvaluationContext,
  verdicts: (id: string) => EntryVerdict,
): string | undefined {
  const current = unkeyedEntry(ctx.manifest, kind);
  if (recorded === null) {
    if (current === undefined) return `${kind} not recorded`;
  } else {
    const record = recorded.find((r): r is WholeRecord => 'sha256' in r && r.kind === kind);
    // No current entry (PD10) or another hash than the recorded one: the input's identity changed.
    if (current === undefined || record === undefined || record.sha256 !== current.sha256) return `${kind} changed`;
  }
  return notCurrent(kind, verdicts(kind));
}

function setProblem(
  kind: ArtifactKind,
  recorded: readonly InputRecord[] | null,
  ctx: EvaluationContext,
  verdicts: (id: string) => EntryVerdict,
): string | undefined {
  // An empty set is a recorded set (FR-037): at record time it has no member to ask about.
  const members = ctx.manifest.artifacts.filter((e) => e.kind === kind).sort(byKey);
  if (recorded !== null) {
    const record = recorded.find((r): r is SetRecord => 'set' in r && r.kind === kind);
    const now = setFingerprint(members.map((m) => ({ key: m.key ?? '', sha256: m.sha256 })));
    if (record === undefined || record.fingerprint !== now) return `set ${kind} changed`;
  }
  for (const member of members) {
    const id = idOf(member.kind, member.key);
    const reason = notCurrent(id, verdicts(id));
    if (reason !== undefined) return reason;
  }
  return undefined;
}

function partProblem(
  name: PartName,
  key: string | undefined,
  recorded: readonly InputRecord[] | null,
  ctx: EvaluationContext,
  verdicts: (id: string) => EntryVerdict,
): string | undefined {
  const { source, keyed } = PART_SOURCES[name];
  const part = keyed && key !== undefined ? `${name}:${key}` : name;
  if (recorded === null) {
    // Record time: the entry behind the part is recorded and current, so the bytes read are the recorded ones
    // (FR-024, FR-047). At status time its own state is never read here (FR-044).
    if (unkeyedEntry(ctx.manifest, source) === undefined) return `${source} not recorded`;
    const reason = notCurrent(source, verdicts(source));
    if (reason !== undefined) return reason;
  }
  // A demo-file part keeps Phase 4's reason form; a snapshot part is prefixed with its source (Phase 6 3.19, SC-014).
  const label = source === 'demo-file' ? `part ${part}` : `${source} part ${part}`;
  const now =
    name === 'replay-map'
      ? snapshotPartFingerprint(ctx.snapshot ?? NO_DOCUMENT, name)
      : partFingerprint(ctx.demo ?? NO_DOCUMENT, part);
  if (now === 'absent' || now === 'unreadable') return `${label} ${now}`;
  if (now.startsWith('version ')) return `${label} ${now}, reads ${String(SNAPSHOT_SCHEMA_VERSION)}`;
  if (recorded !== null) {
    const record = recorded.find((r): r is PartRecord => 'part' in r && r.kind === source && r.part === part);
    if (record === undefined || record.fingerprint !== now) return `${label} changed`;
  }
  return undefined;
}

/**
 * The first input, in the rule's FR-046 order, that is not as recorded or not current (FR-049 wording). With
 * `recorded = null` (record time) it asks only "recorded and current, part usable", and a whole input (or the
 * demo-file behind a part) with no entry gives `<kind> not recorded`. `verdicts` gives the verdict of an entry id.
 */
export function firstProblem(
  rule: KindRule,
  key: string | undefined,
  recorded: readonly InputRecord[] | null,
  ctx: EvaluationContext,
  verdicts: (id: string) => EntryVerdict,
): string | undefined {
  for (const input of rule.inputs) {
    const reason =
      input.type === 'whole'
        ? wholeProblem(input.kind, recorded, ctx, verdicts)
        : input.type === 'set'
          ? setProblem(input.kind, recorded, ctx, verdicts)
          : partProblem(input.part, key, recorded, ctx, verdicts);
    if (reason !== undefined) return reason;
  }
  return undefined;
}

/** One verdict per entry, keyed by entry id (`kind` or `kind:key`), in manifest order; memoised over the rules DAG. */
export function evaluate(ctx: EvaluationContext): ReadonlyMap<string, EntryVerdict> {
  const entries = new Map(ctx.manifest.artifacts.map((e) => [idOf(e.kind, e.key), e] as const));
  const memo = new Map<string, EntryVerdict>();

  const verdictOf = (id: string): EntryVerdict => {
    const known = memo.get(id);
    if (known !== undefined) return known;
    const entry = entries.get(id);
    if (entry === undefined) throw new Error(`staleness: no entry ${id}`);
    const hash = ctx.hashes.get(id);
    if (hash === undefined) throw new Error(`staleness: no hash for entry ${id}`);
    let verdict: EntryVerdict;
    // missing and modified win over stale (FR-043, FR-045).
    if (hash === 'missing') verdict = { state: 'missing' };
    else if (hash.sha256 !== entry.sha256) verdict = { state: 'modified' };
    else {
      const reason = firstProblem(ruleOf(entry.kind), entry.key, entry.inputs, ctx, verdictOf);
      verdict = reason === undefined ? { state: 'current' } : { state: 'stale', reason };
    }
    memo.set(id, verdict);
    return verdict;
  };

  return new Map([...entries.keys()].map((id) => [id, verdictOf(id)] as const));
}
