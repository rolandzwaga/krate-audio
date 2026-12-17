import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { afterEach, beforeEach, describe, expect, it } from 'vitest';

import { ProjectError } from '../../src/project/errors.ts';
import { nodeFsOps } from '../../src/project/fs-ops.ts';

describe('errors', () => {
  it('ProjectError carries code, message and subject', () => {
    const withSubject = new ProjectError('E_KIND_UNKNOWN', 'm', 'x');
    expect(withSubject).toBeInstanceOf(Error);
    expect(withSubject).toBeInstanceOf(ProjectError);
    expect(withSubject.code).toBe('E_KIND_UNKNOWN');
    expect(withSubject.message).toBe('m');
    expect(withSubject.subject).toBe('x');
    expect(withSubject.name).toBe('ProjectError');

    const withoutSubject = new ProjectError('E_WRITE_FAILED', 'n');
    expect(withoutSubject.code).toBe('E_WRITE_FAILED');
    expect(withoutSubject.message).toBe('n');
    expect(withoutSubject.subject).toBeUndefined();
  });
});

describe('fs-ops', () => {
  let dir = '';

  beforeEach(() => {
    dir = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p4-fsops-')));
  });

  afterEach(() => {
    fs.rmSync(dir, { recursive: true, force: true });
  });

  it('nodeFsOps writes, renames and removes', async () => {
    const source = path.join(dir, 'a.tmp');
    const target = path.join(dir, 'b.json');
    const text = '{"x":1}\nzweite Zeile é\n';

    await nodeFsOps.writeFile(source, text);
    expect(fs.readFileSync(source, 'utf8')).toBe(text);

    await nodeFsOps.rename(source, target);
    expect(fs.existsSync(source)).toBe(false);
    expect(fs.readFileSync(target, 'utf8')).toBe(text);

    await nodeFsOps.rm(target);
    expect(fs.existsSync(target)).toBe(false);
  });

  it('nodeFsOps.rm of a missing file does not throw', async () => {
    const missing = path.join(dir, 'never-written.tmp');
    await expect(nodeFsOps.rm(missing)).resolves.toBeUndefined();
    expect(fs.existsSync(missing)).toBe(false);
  });
});
