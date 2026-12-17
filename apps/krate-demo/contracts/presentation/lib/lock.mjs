// The DS11 lock manifest of the Presentation API v1 (Krate Demo Phase 3, T170; FR-072, FR-075; plan
// specs/krate-demo-phase3/plan.md §3.11 first bullet, §3.10 "Pending drafts fail the freeze test").
//
// `v1.lock.json` = { apiVersion: {major, minor}, files: [{ path, sha256 }] } over the locked files: every
// `*.schema.json` beside this lib directory (the 15 wire schemas), presentation_contract.h (both UUIDs, kApiVersion,
// PresentationLimits) and presentation/vst3/presentation_transport.h (both interfaces' method signatures and IID
// literals). Each hash is the SHA-256 of the file's UTF-8 text after CRLF -> LF; paths are repo-relative with '/',
// sorted. apiVersion is read from the header's kApiVersion. The codec header holds no contract constant and is not
// locked.
//
// DS11: a change to a locked file is a version step. A new UUID is a new major (a new interface); any other change
// raises kApiVersion.minor and regenerates this lock in the same commit (`--write`).
//
//   node apps/krate-demo/contracts/presentation/lib/lock.mjs [repoRoot]          checks: exit 0, or 1 with each error
//   node apps/krate-demo/contracts/presentation/lib/lock.mjs --write [repoRoot]  writes v1.lock.json
// The check also fails while presentation-api.md holds a `<!-- pending: lane` draft marker, and `--write` refuses
// to write then. Built-ins only (node:crypto, node:fs, node:path); no network module.

import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

export const LOCK_RELATIVE_PATH = 'apps/krate-demo/contracts/presentation/v1.lock.json';
export const SCHEMA_DIR = 'apps/krate-demo/contracts/presentation';
export const CONTRACT_HEADER_PATH = 'plugins/shared/src/presentation/presentation_contract.h';
export const TRANSPORT_HEADER_PATH = 'plugins/shared/src/presentation/vst3/presentation_transport.h';
export const DOC_RELATIVE_PATH = 'specs/krate-demo/contracts/presentation-api.md';

const PENDING_MARKER_RE = /<!--\s*pending: lane[^>]*-->/g;
const API_VERSION_RE = /kApiVersion\{\.major = (\d+), \.minor = (\d+)\}/;

const abs = (repoRoot, rel) => path.join(repoRoot, ...rel.split('/'));
const readLf = (repoRoot, rel) => fs.readFileSync(abs(repoRoot, rel), 'utf8').replaceAll('\r\n', '\n');
const sha256 = (text) => crypto.createHash('sha256').update(text, 'utf8').digest('hex');

/** The locked files under repoRoot, repo-relative with '/', sorted. */
export function lockedFiles(repoRoot) {
  const schemas = fs.readdirSync(abs(repoRoot, SCHEMA_DIR))
    .filter((n) => n.endsWith('.schema.json'))
    .map((n) => `${SCHEMA_DIR}/${n}`);
  return [...schemas, CONTRACT_HEADER_PATH, TRANSPORT_HEADER_PATH].sort();
}

/** kApiVersion of the contract header as { major, minor }, or null when the header does not state it. */
export function headerApiVersion(repoRoot) {
  const m = API_VERSION_RE.exec(readLf(repoRoot, CONTRACT_HEADER_PATH));
  return m ? { major: Number(m[1]), minor: Number(m[2]) } : null;
}

/** The manifest the files under repoRoot give now. */
export function buildManifest(repoRoot) {
  return {
    apiVersion: headerApiVersion(repoRoot),
    files: lockedFiles(repoRoot).map((rel) => ({ path: rel, sha256: sha256(readLf(repoRoot, rel)) })),
  };
}

/** Every `<!-- pending: lane ... -->` marker of a markdown text: [{ line, section, marker }], section = the level-1
 * or level-2 heading it sits under. */
export function pendingMarkers(text) {
  const found = [];
  let section = '';
  text.replaceAll('\r\n', '\n').split('\n').forEach((line, i) => {
    if (/^#{1,2}\s/.test(line)) section = line.replace(/^#{1,2}\s+/, '').trim();
    for (const m of line.matchAll(PENDING_MARKER_RE)) found.push({ line: i + 1, section, marker: m[0] });
  });
  return found;
}

function markerErrors(repoRoot) {
  return pendingMarkers(readLf(repoRoot, DOC_RELATIVE_PATH)).map(
    (p) => `${DOC_RELATIVE_PATH}:${p.line}: draft marker ${p.marker} in section "${p.section}"`);
}

/** Every error of the lock under repoRoot, as strings; [] when the lock holds. */
export function checkLock(repoRoot) {
  const errors = [];
  const lockFile = abs(repoRoot, LOCK_RELATIVE_PATH);
  if (!fs.existsSync(lockFile)) {
    errors.push(`${LOCK_RELATIVE_PATH}: missing (write it with lib/lock.mjs --write)`);
  } else {
    const locked = JSON.parse(fs.readFileSync(lockFile, 'utf8'));
    const now = buildManifest(repoRoot);
    if (JSON.stringify(locked.apiVersion) !== JSON.stringify(now.apiVersion)) {
      errors.push(`${LOCK_RELATIVE_PATH}: apiVersion ${JSON.stringify(locked.apiVersion)} differs from the header's ` +
        `kApiVersion ${JSON.stringify(now.apiVersion)}`);
    }
    const lockedByPath = new Map(locked.files.map((f) => [f.path, f.sha256]));
    const nowByPath = new Map(now.files.map((f) => [f.path, f.sha256]));
    for (const [rel, hash] of nowByPath) {
      if (!lockedByPath.has(rel)) errors.push(`${rel}: not in ${LOCK_RELATIVE_PATH}`);
      else if (lockedByPath.get(rel) !== hash) {
        errors.push(`${rel}: SHA-256 ${hash} differs from the lock's ${lockedByPath.get(rel)} (a DS11 version step)`);
      }
    }
    for (const rel of lockedByPath.keys()) if (!nowByPath.has(rel)) errors.push(`${rel}: locked but missing`);
  }
  errors.push(...markerErrors(repoRoot));
  return errors;
}

if (process.argv[1] && path.resolve(process.argv[1]) === import.meta.filename) {
  const args = process.argv.slice(2);
  const write = args.includes('--write');
  const repoRoot = path.resolve(args.find((a) => a !== '--write') ??
    path.join(import.meta.dirname, '..', '..', '..', '..', '..'));
  if (write) {
    const markers = markerErrors(repoRoot);
    if (markers.length > 0) {
      for (const e of markers) console.log(e);
      console.log('lock: not written, presentation-api.md still holds draft markers');
      process.exit(1);
    }
    const manifest = buildManifest(repoRoot);
    fs.writeFileSync(abs(repoRoot, LOCK_RELATIVE_PATH), JSON.stringify(manifest, null, 2) + '\n');
    console.log(`lock: wrote ${LOCK_RELATIVE_PATH} (${manifest.files.length} files, apiVersion ` +
      `${manifest.apiVersion?.major}.${manifest.apiVersion?.minor})`);
  } else {
    const errors = checkLock(repoRoot);
    for (const e of errors) console.log(e);
    if (errors.length > 0) process.exit(1);
    console.log('lock: holds');
  }
}
