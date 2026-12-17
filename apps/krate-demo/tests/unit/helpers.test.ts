// The test helpers keep every test off the real system (specs/krate-demo-phase4/spec.md FR-091 to FR-093; plan
// section 6 and section 7 "Helpers"; tasks.md T004).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { resolveCliEntry, runCliChild, withEnv } from '../helpers/cli.ts';
import { listTree } from '../helpers/listing.ts';
import { removeTempTree, useTempDir } from '../helpers/temp-dir.ts';
import type { TreeRemovalOps } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

describe('helpers', () => {
  const temp = useTempDir();
  let capturedDir = '';
  let capturedJunction = '';

  it('useTempDir gives a real path under the OS temp dir and removes it', () => {
    const dir = temp.path;
    expect(fs.existsSync(dir)).toBe(true);
    expect(fs.statSync(dir).isDirectory()).toBe(true);
    expect(dir).toBe(fs.realpathSync.native(dir));
    expect(dir.startsWith(fs.realpathSync.native(os.tmpdir()))).toBe(true);
    expect(path.basename(dir).startsWith('krate-demo-p4-')).toBe(true);
    fs.writeFileSync(path.join(dir, 'left-behind.txt'), 'x');
    capturedDir = dir;
  });

  it('useTempDir removed the previous test directory and gives a new one', () => {
    expect(capturedDir).not.toBe('');
    expect(fs.existsSync(capturedDir)).toBe(false);
    expect(temp.path).not.toBe(capturedDir);
  });

  it('a junction is unlinked before the recursive delete', () => {
    const target = path.join(temp.path, 'target');
    fs.mkdirSync(target);
    fs.writeFileSync(path.join(target, 'keep.txt'), 'keep');
    const link = path.join(temp.path, 'j');

    temp.junction(link, target);
    expect(fs.lstatSync(link).isSymbolicLink()).toBe(true);
    expect(fs.readFileSync(path.join(link, 'keep.txt'), 'utf8')).toBe('keep');
    expect(temp.junctions).toEqual([link]);

    // The removal itself: a tree holding a junction to a directory outside that tree. The spy records the order.
    const tree = path.join(temp.path, 'tree');
    fs.mkdirSync(tree);
    const inner = path.join(tree, 'inner-j');
    temp.junction(inner, target);
    const calls: string[] = [];
    const spy: TreeRemovalOps = {
      unlinkSync: (p) => {
        calls.push(`unlink ${p}`);
        fs.unlinkSync(p);
      },
      rmSync: (p, options) => {
        calls.push(`rm ${p}`);
        fs.rmSync(p, options);
      },
    };
    removeTempTree(tree, [inner], spy);
    expect(calls).toEqual([`unlink ${inner}`, `rm ${tree}`]);
    expect(fs.existsSync(tree)).toBe(false);
    expect(fs.readFileSync(path.join(target, 'keep.txt'), 'utf8')).toBe('keep');

    capturedJunction = link;
  });

  it('the junction and its temp dir are gone after cleanup', () => {
    expect(capturedJunction).not.toBe('');
    expect(fs.existsSync(path.dirname(capturedJunction))).toBe(false);
    expect(temp.junctions).toEqual([]);
  });

  it('junction refuses a target or a link outside the temp root', () => {
    const outside = fs.realpathSync.native(os.tmpdir());
    expect(() => {
      temp.junction(path.join(temp.path, 'out'), outside);
    }).toThrow(/outside the temp root/);
    expect(() => {
      temp.junction(path.join(outside, 'krate-demo-p4-never'), temp.path);
    }).toThrow(/outside the temp root/);
    expect(() => {
      temp.junction(path.join(temp.path, 'self'), temp.path);
    }).toThrow(/outside the temp root/);
    expect(fs.existsSync(path.join(temp.path, 'out'))).toBe(false);
    expect(fs.existsSync(path.join(outside, 'krate-demo-p4-never'))).toBe(false);
    expect(temp.junctions).toEqual([]);
  });

  it('withEnv replaces every letter case of a name', () => {
    const replaced = withEnv({ COMMONPROGRAMFILES: 'a', commonprogramfiles: 'b', OTHER: 'o' }, { CommonProgramFiles: 'c' });
    expect(replaced).toStrictEqual({ OTHER: 'o', CommonProgramFiles: 'c' });

    const removed = withEnv({ LOCALAPPDATA: 'x', LocalAppData: 'y', KEEP: 'k' }, {}, ['localappdata']);
    expect(removed).toStrictEqual({ KEEP: 'k' });

    const base = { PATH: 'p' };
    withEnv(base, { PATH: 'q' });
    expect(base).toStrictEqual({ PATH: 'p' });
  });

  it('stubVst3Roots builds the four variables', () => {
    const root = temp.path;
    const stubs = stubVst3Roots(root);
    const { overrides, roots } = stubs;

    expect(Object.keys(overrides).sort()).toEqual(
      ['CommonProgramFiles', 'CommonProgramFiles(x86)', 'CommonProgramW6432', 'LOCALAPPDATA'].sort(),
    );
    for (const value of Object.values(overrides)) {
      expect(value.startsWith(root + path.sep)).toBe(true);
    }
    expect(overrides.CommonProgramW6432).toBe(overrides.CommonProgramFiles);
    expect(overrides['CommonProgramFiles(x86)']).not.toBe(overrides.CommonProgramFiles);

    expect(roots.local).toBe(path.join(overrides.LOCALAPPDATA, 'Programs', 'Common', 'VST3'));
    expect(roots.common).toBe(path.join(overrides.CommonProgramFiles, 'VST3'));
    expect(roots.common86).toBe(path.join(overrides['CommonProgramFiles(x86)'], 'VST3'));
    for (const dir of [roots.local, roots.common, roots.common86]) {
      expect(fs.statSync(dir).isDirectory()).toBe(true);
    }
  });

  it('listTree lists path, size, mtime and SHA-256', () => {
    const root = temp.path;
    const aBytes = Buffer.from('alpha\n', 'utf8');
    const bBytes = Buffer.from('second file, longer\n', 'utf8');
    fs.writeFileSync(path.join(root, 'a.txt'), aBytes);
    fs.mkdirSync(path.join(root, 'd'));
    fs.writeFileSync(path.join(root, 'd', 'b.txt'), bBytes);
    temp.junction(path.join(root, 'j'), path.join(root, 'd'));

    const listing = listTree(root);
    expect(listing.map((e) => e.path)).toEqual(['a.txt', 'd', 'd/b.txt', 'j']);

    const byPath = new Map(listing.map((e) => [e.path, e]));
    const a = byPath.get('a.txt');
    const b = byPath.get('d/b.txt');
    expect(a?.kind).toBe('file');
    expect(a?.size).toBe(aBytes.length);
    expect(a?.mtimeMs).toBe(fs.lstatSync(path.join(root, 'a.txt')).mtimeMs);
    expect(a?.sha256).toBe(createHash('sha256').update(aBytes).digest('hex'));
    expect(b?.kind).toBe('file');
    expect(b?.size).toBe(bBytes.length);
    expect(b?.sha256).toBe(createHash('sha256').update(bBytes).digest('hex'));
    expect(byPath.get('d')?.kind).toBe('dir');
    expect(byPath.get('d')?.sha256).toBeUndefined();
    const j = byPath.get('j');
    expect(j?.kind).toBe('link');
    expect(j?.sha256).toBeUndefined();
  });

  it('runCliChild resolves the entry from the krate-demo script', () => {
    const entry = resolveCliEntry();
    expect(path.isAbsolute(entry)).toBe(true);
    expect(entry.split(path.sep).join('/').endsWith('/src/cli/main.ts')).toBe(true);
    expect(fs.statSync(entry).isFile()).toBe(true);

    // The child runs to an exit of its own in the given cwd (never killed by the timeout).
    const result = runCliChild(['--version'], { cwd: temp.path, env: withEnv(process.env, {}) });
    expect(result.signal).toBeNull();
    expect(typeof result.status).toBe('number');
  });
});
