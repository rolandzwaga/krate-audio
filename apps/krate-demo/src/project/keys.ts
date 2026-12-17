// Per-segment keys (plan §3.2.2; FR-019, PD13): safe as one Windows path segment, unique per kind ignoring case.

export const KEY_PATTERN = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;
const RESERVED = /^(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)/i;

/** KEY_PATTERN, not ending in '.', not a Windows reserved device name with or without an extension. */
export function isSafeKey(key: string): boolean {
  return KEY_PATTERN.test(key) && !key.endsWith('.') && !RESERVED.test(key);
}

/** True when two keys name one directory on NTFS; exact for FR-019's ASCII-only alphabet (PD13). */
export function sameKeyOnDisk(a: string, b: string): boolean {
  return a.toLowerCase() === b.toLowerCase();
}
