// The engine's fs seam and its atomic write (specs/krate-demo-phase10/tasks.md T011; plan section 3.11, PD10; spec
// FR-012): nodeEngineFs over node:fs/promises, and writeFileAtomic's rename retry (5 attempts, 50 ms, EPERM / EACCES /
// EBUSY) moved from src/cli/validate.ts:26-56.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { type EngineFs, nodeEngineFs, writeFileAtomic } from '../../src/engine/fs.ts';
import { ProjectError } from '../../src/project/index.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

function codeOf(error: unknown): unknown {
  return error instanceof Error && 'code' in error ? error.code : undefined;
}

function fsError(code: string): Error {
  return Object.assign(new Error(`${code}: simulated`), { code });
}

/** nodeEngineFs with `rename` replaced; counts the rename calls. */
function seamWithRename(rename: (from: string, to: string, call: number) => Promise<void>): {
  readonly seam: EngineFs;
  readonly calls: () => number;
} {
  let calls = 0;
  const seam: EngineFs = {
    ...nodeEngineFs,
    rename: (from, to) => {
      calls += 1;
      return rename(from, to, calls);
    },
  };
  return { seam, calls: () => calls };
}

describe('engine fs seam', () => {
  const temp = useTempDir('krate-demo-p10-fs-');

  it('reads back what it wrote (string and bytes)', async () => {
    const text = path.join(temp.path, 'a.txt');
    await nodeEngineFs.writeFile(text, 'hello');
    expect(Buffer.from(await nodeEngineFs.readFile(text)).toString('utf8')).toBe('hello');

    const bytes = path.join(temp.path, 'b.bin');
    await nodeEngineFs.writeFile(bytes, new Uint8Array([1, 2, 3]));
    expect([...(await nodeEngineFs.readFile(bytes))]).toEqual([1, 2, 3]);

    await nodeEngineFs.appendFile(text, ' world');
    expect(fs.readFileSync(text, 'utf8')).toBe('hello world');
  });

  it("writeFile with flag 'wx' rejects EEXIST on an existing file", async () => {
    const p = path.join(temp.path, 'lock');
    await nodeEngineFs.writeFile(p, 'first', { flag: 'wx' });
    const error: unknown = await nodeEngineFs.writeFile(p, 'second', { flag: 'wx' }).catch((e: unknown) => e);
    expect(codeOf(error)).toBe('EEXIST');
    expect(fs.readFileSync(p, 'utf8')).toBe('first');
  });

  it('mkdir is recursive and accepts an existing directory', async () => {
    const deep = path.join(temp.path, 'x', 'y', 'z');
    await nodeEngineFs.mkdir(deep);
    expect(fs.statSync(deep).isDirectory()).toBe(true);
    await expect(nodeEngineFs.mkdir(deep)).resolves.toBeUndefined();
  });

  it('rm removes a file and resolves on a missing one', async () => {
    const p = path.join(temp.path, 'gone.txt');
    fs.writeFileSync(p, 'x');
    await nodeEngineFs.rm(p);
    expect(fs.existsSync(p)).toBe(false);
    await expect(nodeEngineFs.rm(p)).resolves.toBeUndefined();
  });

  it('stat gives the size, and null for a missing file', async () => {
    const p = path.join(temp.path, 'five.txt');
    fs.writeFileSync(p, '12345');
    await expect(nodeEngineFs.stat(p)).resolves.toEqual({ size: 5 });
    await expect(nodeEngineFs.stat(path.join(temp.path, 'missing'))).resolves.toBeNull();
  });

  it('rename moves a file', async () => {
    const from = path.join(temp.path, 'from.txt');
    const to = path.join(temp.path, 'to.txt');
    fs.writeFileSync(from, 'moved');
    await nodeEngineFs.rename(from, to);
    expect(fs.existsSync(from)).toBe(false);
    expect(fs.readFileSync(to, 'utf8')).toBe('moved');
  });

  it('writeFileAtomic leaves only the target (no .tmp file) and replaces an existing one', async () => {
    const target = path.join(temp.path, 'record.json');
    await writeFileAtomic(nodeEngineFs, target, '{"v":1}');
    expect(fs.readFileSync(target, 'utf8')).toBe('{"v":1}');
    expect(fs.readdirSync(temp.path)).toEqual(['record.json']);

    await writeFileAtomic(nodeEngineFs, target, '{"v":2}');
    expect(fs.readFileSync(target, 'utf8')).toBe('{"v":2}');
    expect(fs.readdirSync(temp.path)).toEqual(['record.json']);
  });

  it('writeFileAtomic retries a rename that rejects EBUSY once, then writes the target', async () => {
    const target = path.join(temp.path, 'record.json');
    const { seam, calls } = seamWithRename((from, to, call) =>
      call === 1 ? Promise.reject(fsError('EBUSY')) : nodeEngineFs.rename(from, to),
    );
    await writeFileAtomic(seam, target, 'after retry');
    expect(calls()).toBe(2);
    expect(fs.readFileSync(target, 'utf8')).toBe('after retry');
    expect(fs.readdirSync(temp.path)).toEqual(['record.json']);
  });

  it('writeFileAtomic gives up after 5 EACCES renames with E_WRITE_FAILED naming the file, leaving no .tmp', async () => {
    const target = path.join(temp.path, 'record.json');
    const { seam, calls } = seamWithRename(() => Promise.reject(fsError('EACCES')));
    const error: unknown = await writeFileAtomic(seam, target, 'never').catch((e: unknown) => e);
    expect(error).toBeInstanceOf(ProjectError);
    const projectError = error as ProjectError;
    expect(projectError.code).toBe('E_WRITE_FAILED');
    expect(projectError.message).toContain('record.json');
    expect(projectError.subject).toBe(target);
    expect(calls()).toBe(5);
    expect(fs.readdirSync(temp.path)).toEqual([]);
  });

  it('writeFileAtomic fails at once on a non-transient rename error', async () => {
    const target = path.join(temp.path, 'record.json');
    const { seam, calls } = seamWithRename(() => Promise.reject(fsError('ENOSPC')));
    const error: unknown = await writeFileAtomic(seam, target, 'never').catch((e: unknown) => e);
    expect(error).toBeInstanceOf(ProjectError);
    expect((error as ProjectError).code).toBe('E_WRITE_FAILED');
    expect(calls()).toBe(1);
    expect(fs.readdirSync(temp.path)).toEqual([]);
  });
});
