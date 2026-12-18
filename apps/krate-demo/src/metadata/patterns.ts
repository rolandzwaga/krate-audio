// The MIDI pattern loader (specs/krate-demo-phase6/plan.md section 3.8; DS11, FR-031). Per `*.json` file in name
// order: the version, the schema, the file name, then the rules a schema cannot state (non-decreasing times, every
// time within `durationMs`, no re-start of a sounding note, every noteOn closed), and last the proof that the events
// expand through Phase 5's `expandMidi` as one `sequence` form. `sources` holds each file's byte SHA-256.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { HostAdapterError } from '../host/errors.ts';
import { expandMidi } from '../host/midi.ts';
import { sha256Hex } from '../project/hash.ts';
import { MetadataError } from './errors.ts';
import { validatePatternShape } from './schemas.ts';
import type { DemoPattern } from './types.ts';

export interface LoadedPatterns {
  readonly patterns: readonly DemoPattern[];
  readonly sources: readonly { readonly id: string; readonly sha256: string }[];
}

/** `apps/krate-demo/patterns/`, the plugin-neutral patterns (plan section 3.21). */
export const DEFAULT_PATTERN_DIR: string = fileURLToPath(new URL('../../patterns/', import.meta.url));

const PATTERN_SCHEMA_VERSION = 1;

/** 48 kHz runs the expansion only; nothing is rendered (plan section 3.8). */
const EXPANSION_SAMPLE_RATE = 48000;

function refuse(file: string, index: number, rule: string, detail: string): never {
  throw new MetadataError('pattern_invalid', `${file}: event ${String(index)}: rule "${rule}": ${detail}`, {
    file,
    event: index,
    rule,
  });
}

/** `event <i>` for an issue under `/events/<i>`, so the message names the event index. */
function describeIssue(issue: { readonly keyword: string; readonly instancePath: string; readonly message: string }): string {
  const event = /^\/events\/(\d+)/.exec(issue.instancePath);
  const site = event === null ? issue.instancePath || '/' : `event ${event[1] ?? ''} (${issue.instancePath})`;
  return `${site} ${issue.keyword}: ${issue.message}`;
}

/** DS11's ordering, duration, re-start and closure rules (plan section 3.8 steps 4 to 6). */
function checkRules(file: string, pattern: DemoPattern): void {
  const sounding = new Map<string, number>(); // `<channel>:<note>` to the index of the noteOn that started it
  let previousMs = 0;
  pattern.events.forEach((event, index) => {
    if (event.timeMs < previousMs) {
      refuse(file, index, 'times non-decreasing', `timeMs ${String(event.timeMs)} is before ${String(previousMs)}`);
    }
    previousMs = event.timeMs;
    if (event.timeMs > pattern.durationMs) {
      refuse(file, index, 'timeMs <= durationMs', `timeMs ${String(event.timeMs)} is after durationMs ${String(pattern.durationMs)}`);
    }
    const key = `${String(event.channel)}:${String(event.note)}`;
    const note = `channel ${String(event.channel)} note ${String(event.note)}`;
    const startedAt = sounding.get(key);
    if (event.type === 'noteOn') {
      if (startedAt !== undefined) {
        refuse(file, index, 'no re-start of a sounding note', `noteOn of ${note} while it sounds since event ${String(startedAt)}`);
      }
      sounding.set(key, index);
    } else {
      if (startedAt === undefined) refuse(file, index, 'noteOff closes a sounding note', `noteOff of ${note} with no sounding note`);
      sounding.delete(key);
    }
  });
  const unclosed = [...sounding.values()].sort((a, b) => a - b)[0];
  if (unclosed !== undefined) {
    const event = pattern.events[unclosed];
    refuse(file, unclosed, 'every noteOn closed', `noteOn of channel ${String(event?.channel)} note ${String(event?.note)} has no later noteOff`);
  }
}

function loadOne(file: string): { readonly pattern: DemoPattern; readonly sha256: string } {
  const bytes = fs.readFileSync(file);
  let value: unknown;
  try {
    value = JSON.parse(bytes.toString('utf8'));
  } catch (error) {
    throw new MetadataError('pattern_invalid', `${file}: not JSON: ${error instanceof Error ? error.message : String(error)}`, { file });
  }

  // 1. The version, before the schema (FR-056).
  if (typeof value === 'object' && value !== null && !Array.isArray(value) && 'schemaVersion' in value) {
    const found = value.schemaVersion;
    if (found !== PATTERN_SCHEMA_VERSION) {
      throw new MetadataError(
        'schema_version',
        `${file}: pattern schemaVersion ${String(found)}, this build reads ${String(PATTERN_SCHEMA_VERSION)}`,
        { file, found, expected: PATTERN_SCHEMA_VERSION },
      );
    }
  }

  // 2. The schema.
  const issues = validatePatternShape(value);
  if (issues.length > 0) {
    throw new MetadataError('pattern_invalid', `${file}: schema: ${issues.map(describeIssue).join('; ')}`, { file, issues });
  }
  const { id, name, description, durationMs, events } = value as DemoPattern;
  const pattern: DemoPattern = { id, name, description, durationMs, events };

  // 3. The file name.
  const expected = `${id}.json`;
  if (path.basename(file) !== expected) {
    throw new MetadataError('pattern_file_name', `${file}: rule "the file name is <id>.json": pattern ${id} must be in ${expected}`, {
      file,
      id,
      expected,
    });
  }

  // 4 to 6. The rules the schema cannot state.
  checkRules(file, pattern);

  // The expansion proof (FR-031): any adapter refusal becomes pattern_invalid with its name.
  try {
    expandMidi([{ kind: 'sequence', atMs: 0, steps: events.map((event) => ({ kind: 'event' as const, event })) }], {
      sampleRate: EXPANSION_SAMPLE_RATE,
    });
  } catch (error) {
    const adapterError = error instanceof HostAdapterError ? error.name_ : error instanceof Error ? error.name : 'unknown';
    const reason = error instanceof Error ? error.message : String(error);
    throw new MetadataError('pattern_invalid', `${file}: expandMidi refused the pattern (${adapterError}): ${reason}`, {
      file,
      adapterError,
    });
  }

  return { pattern, sha256: sha256Hex(bytes) };
}

/** Loads every `*.json` in `dir`, in name order (ordinal compare). Throws a `MetadataError` naming the file. */
export function loadPatterns(dir: string): LoadedPatterns {
  const files = fs
    .readdirSync(dir, { withFileTypes: true })
    .filter((entry) => entry.isFile() && entry.name.endsWith('.json'))
    .map((entry) => entry.name)
    .sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
  const loaded = files.map((name) => loadOne(path.join(dir, name)));
  return {
    patterns: loaded.map((l) => l.pattern),
    sources: loaded.map((l) => ({ id: l.pattern.id, sha256: l.sha256 })),
  };
}
