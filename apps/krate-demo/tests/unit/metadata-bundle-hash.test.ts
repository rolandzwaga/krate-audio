// The bundle hash (specs/krate-demo-phase6/spec.md DS4; plan section 3.9 and section 7.2 row
// `metadata-bundle-hash.test.ts`; tasks.md T016). Every expected hash is built here from DS4's text with node:crypto
// over the bytes the test wrote, never from the code under test: for a `.vst3` directory, one line per regular file
// `<path relative to the bundle, '/' separators>\t<byte count>\t<SHA-256 hex of the file>\n`, sorted by path in
// ordinal UTF-8 order, then the SHA-256 of the concatenation; for a single-file `.vst3`, the SHA-256 of the file.

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { bundleSha256 } from '../../src/metadata/bundle-hash.ts';
import { MetadataError } from '../../src/metadata/errors.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

function sha256(data: string | Uint8Array): string {
  return createHash('sha256').update(data).digest('hex');
}

/** DS4's listing hash over files given IN THE ORDER THE TEST WRITES THEM (the test author sorts by hand). */
function listingHash(files: readonly (readonly [string, Buffer])[]): string {
  return sha256(files.map(([rel, bytes]) => `${rel}\t${String(bytes.length)}\t${sha256(bytes)}\n`).join(''));
}

/** Writes `rel` ('/' separators) below `root` with `bytes`, creating its directories. */
function put(root: string, rel: string, bytes: Buffer): void {
  const p = path.join(root, ...rel.split('/'));
  fs.mkdirSync(path.dirname(p), { recursive: true });
  fs.writeFileSync(p, bytes);
}

/**
 * The 8.3 short form of `dir` as cmd.exe reports it (a test-only read, plan section 7.2). spawnSync rather than the
 * plan's execFileSync: @types/node types `windowsVerbatimArguments` on spawn options only (child_process.d.ts:675).
 */
function shortPathOf(dir: string): string {
  const run = spawnSync('cmd.exe', ['/d', '/s', '/c', `for %I in ("${dir}") do @echo %~sI`], {
    windowsVerbatimArguments: true,
    encoding: 'utf8',
  });
  if (run.status !== 0) throw new Error(`cmd.exe short-path read of ${dir} failed: ${run.stderr}`);
  return run.stdout.trim();
}

const LONG_PARENT = 'long bundle parent';

/** Whether the temp volume gives a long-named directory an 8.3 short name; decided once, before the cases are named. */
function tempVolumeHasShortNames(): boolean {
  const probe = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p6-83-')));
  try {
    const dir = path.join(probe, LONG_PARENT);
    fs.mkdirSync(dir);
    return shortPathOf(dir) !== dir;
  } finally {
    fs.rmSync(probe, { recursive: true, force: true });
  }
}

const SHORT_NAMES = tempVolumeHasShortNames();

/** A Profundum-like bundle (spec.md "Build tree" row): binary, resources, desktop.ini, icon. */
const BUNDLE_FILES: readonly (readonly [string, Buffer])[] = [
  ['Contents/Resources/editor.uidesc', Buffer.from('<vstgui-ui-description version="1"/>\n', 'utf8')],
  ['Contents/Resources/moduleinfo.json', Buffer.from('{"Name":"Plug"}\n', 'utf8')],
  ['Contents/x86_64-win/Plug.vst3', Buffer.from([0x4d, 0x5a, 0x90, 0x00, 0x03, 0x00, 0xff, 0x00])],
  ['PlugIn.ico', Buffer.from([0x00, 0x00, 0x01, 0x00])],
  ['desktop.ini', Buffer.from('[.ShellClassInfo]\r\nIconResource=PlugIn.ico,0\r\n', 'utf8')],
];

function makeBundle(at: string): void {
  for (const [rel, bytes] of BUNDLE_FILES) put(at, rel, bytes);
}

/** The MetadataError `bundleSha256(bundle)` throws; fails the case when it returns or throws anything else. */
function refusalOf(bundle: string): MetadataError {
  let caught: unknown;
  try {
    bundleSha256(bundle);
  } catch (error) {
    caught = error;
  }
  expect(caught).toBeInstanceOf(MetadataError);
  return caught as MetadataError;
}

/** The same path with the drive letter in the other case. */
function otherDriveCase(p: string): string {
  const letter = p.charAt(0);
  const flipped = letter === letter.toUpperCase() ? letter.toLowerCase() : letter.toUpperCase();
  return flipped + p.slice(1);
}

describe('bundleSha256 (DS4)', () => {
  const temp = useTempDir('krate-demo-p6-');

  it('directory listing hash equals a hand-built listing', () => {
    const bundle = path.join(temp.path, 'Plug.vst3');
    makeBundle(bundle);
    // An empty directory contributes no line.
    fs.mkdirSync(path.join(bundle, 'Contents', 'empty'));
    expect(bundleSha256(bundle)).toBe(listingHash(BUNDLE_FILES));
  });

  it('ordinal UTF-8 order (e.g. "B" before "a", "é" after "z")', () => {
    const bundle = path.join(temp.path, 'Order.vst3');
    // Hand-sorted by UTF-8 bytes: 'B' 0x42 < 'a' 0x61 < 'z' 0x7a < 'é' 0xc3 0xa9; NTFS lists them a, B, z, é.
    const upperB = ['B', Buffer.from('upper b', 'utf8')] as const;
    const lowerA = ['a', Buffer.from('lower a', 'utf8')] as const;
    const z = ['z', Buffer.from('zed', 'utf8')] as const;
    const eAcute = ['é', Buffer.from('e acute', 'utf8')] as const;
    const files = [upperB, lowerA, z, eAcute];
    for (const [rel, bytes] of files) put(bundle, rel, bytes);
    expect(bundleSha256(bundle)).toBe(listingHash(files));
    // A locale or case-folding order (a, B, z, é) gives another value: the order is what the case pins.
    expect(bundleSha256(bundle)).not.toBe(listingHash([lowerA, upperB, z, eAcute]));
  });

  it('single-file bundle = file hash', () => {
    const bundle = path.join(temp.path, 'Single.vst3');
    const bytes = Buffer.from([0x4d, 0x5a, 0x01, 0x02, 0x03, 0x04, 0x05]);
    fs.writeFileSync(bundle, bytes);
    expect(bundleSha256(bundle)).toBe(sha256(bytes));
  });

  it('junction inside refused bundle_link_refused, naming the path', () => {
    const bundle = path.join(temp.path, 'Linked.vst3');
    makeBundle(bundle);
    const link = path.join(bundle, 'Contents', 'Shared');
    // The target lies INSIDE the bundle: a link is refused whatever it points at.
    temp.junction(link, path.join(bundle, 'Contents', 'Resources'));
    const err = refusalOf(bundle);
    expect(err.name_).toBe('bundle_link_refused');
    expect(err.message).toContain(link);
  });

  it('junction inside pointing outside the bundle refused bundle_link_refused, naming the path', () => {
    const bundle = path.join(temp.path, 'Out.vst3');
    makeBundle(bundle);
    const outside = path.join(temp.path, 'outside');
    put(outside, 'secret.bin', Buffer.from('outside', 'utf8'));
    const link = path.join(bundle, 'Contents', 'x86_64-win', 'more');
    temp.junction(link, outside);
    const err = refusalOf(bundle);
    expect(err.name_).toBe('bundle_link_refused');
    expect(err.message).toContain(link);
  });

  it('the bundle path given with the other drive-letter case hashes, same value', () => {
    const bundle = path.join(temp.path, 'Case.vst3');
    makeBundle(bundle);
    const other = otherDriveCase(bundle);
    expect(other).not.toBe(bundle);
    expect(bundleSha256(other)).toBe(listingHash(BUNDLE_FILES));
    expect(bundleSha256(other)).toBe(bundleSha256(bundle));
  });

  it(
    SHORT_NAMES
      ? 'the bundle path given as an 8.3 short path hashes, same value'
      : 'the 8.3 short path equals the long path on this volume (8.3 names disabled), same value',
    () => {
      const parent = path.join(temp.path, LONG_PARENT);
      const bundle = path.join(parent, 'Plug.vst3');
      makeBundle(bundle);
      const shortParent = shortPathOf(parent);
      if (SHORT_NAMES) {
        expect(shortParent).not.toBe(parent);
        expect(shortParent.toLowerCase()).not.toContain(LONG_PARENT);
      } else {
        expect(shortParent).toBe(parent);
      }
      const shortBundle = path.join(shortParent, 'Plug.vst3');
      expect(fs.statSync(shortBundle).isDirectory()).toBe(true);
      expect(bundleSha256(shortBundle)).toBe(listingHash(BUNDLE_FILES));
      expect(bundleSha256(shortBundle)).toBe(bundleSha256(bundle));
    },
  );

  it('a bundle reached through a junction ABOVE it hashes, same value', () => {
    const realParent = path.join(temp.path, 'real parent');
    const bundle = path.join(realParent, 'Plug.vst3');
    makeBundle(bundle);
    const via = path.join(temp.path, 'via');
    temp.junction(via, realParent);
    const throughJunction = path.join(via, 'Plug.vst3');
    expect(bundleSha256(throughJunction)).toBe(listingHash(BUNDLE_FILES));
    expect(bundleSha256(throughJunction)).toBe(bundleSha256(bundle));
  });
});
