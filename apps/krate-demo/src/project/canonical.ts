// Canonical JSON (plan §3.2.3; FR-036) and the set fingerprint (FR-037).

import { sha256Hex } from './hash.ts';

/** Object keys sorted by UTF-16 code unit, arrays in order, strings and numbers as JSON.stringify writes them. */
export function canonicalJson(value: unknown): string {
  if (value === null || typeof value === 'boolean' || typeof value === 'number' || typeof value === 'string') {
    return JSON.stringify(value);
  }
  if (Array.isArray(value)) {
    return `[${value.map((element: unknown) => canonicalJson(element)).join(',')}]`;
  }
  if (typeof value === 'object') {
    const record = value as Readonly<Record<string, unknown>>;
    const members = Object.keys(record)
      .sort()
      .map((key) => `${JSON.stringify(key)}:${canonicalJson(record[key])}`);
    return `{${members.join(',')}}`;
  }
  throw new TypeError(`canonicalJson: a ${typeof value} is not a JSON value`);
}

/** SHA-256 of the canonical JSON of the key-sorted [key, sha256] list; an empty set is sha256Hex('[]'). */
export function setFingerprint(members: readonly { key: string; sha256: string }[]): string {
  const sorted = [...members].sort((a, b) => (a.key < b.key ? -1 : a.key > b.key ? 1 : 0));
  return sha256Hex(canonicalJson(sorted.map((m) => [m.key, m.sha256])));
}
