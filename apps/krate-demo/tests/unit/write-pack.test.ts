// The pack writer (specs/krate-demo-phase8/plan.md PD4 and section 3.7; tasks.md T014; FR-005 at unit level): a staging
// directory beside the pack, the files in the given order, one rename with the transient-error retry, and no staging
// tree left behind by any failure.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import type { PackFile } from '../../src/authoring/build-pack.ts';
import { PackError } from '../../src/authoring/errors.ts';
import { nodePackFsOps, type PackFsOps, writePack } from '../../src/authoring/write-pack.ts';
import { listTree } from '../helpers/listing.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const PLUGIN_ID = 'example_synth';
const PACK_NAME = `${PLUGIN_ID}-authoring-pack`;
const STAGING_NAME = /^\.example_synth-authoring-pack\.\d+\.[0-9a-f]{8}\.tmp$/;

const utf8 = (text: string): Uint8Array => new TextEncoder().encode(text);

const FILES: readonly PackFile[] = [
  { path: 'AUTHORING.md', bytes: utf8('# Authoring\n\nZweite Zeile é\n') },
  { path: 'catalog.json', bytes: utf8('{\n  "schemaVersion": 1\n}\n') },
  { path: 'examples/a.json', bytes: Uint8Array.from([0xef, 0xbb, 0xbf, 0x7b, 0x7d, 0x0a]) },
];

type Call =
  | { readonly op: 'mkdir'; readonly dir: string; readonly recursive: boolean }
  | { readonly op: 'writeFile'; readonly file: string; readonly data: Buffer }
  | { readonly op: 'rename'; readonly from: string; readonly to: string }
  | { readonly op: 'rmTree'; readonly dir: string };

/** Wraps `inner`, recording every call before it is passed on. */
function recording(inner: PackFsOps = nodePackFsOps): { readonly ops: PackFsOps; readonly calls: Call[] } {
  const calls: Call[] = [];
  const ops: PackFsOps = {
    mkdir: (dir, options) => {
      calls.push({ op: 'mkdir', dir, recursive: options.recursive });
      return inner.mkdir(dir, options);
    },
    writeFile: (file, data) => {
      calls.push({ op: 'writeFile', file, data: Buffer.from(data) });
      return inner.writeFile(file, data);
    },
    rename: (from, to) => {
      calls.push({ op: 'rename', from, to });
      return inner.rename(from, to);
    },
    rmTree: (dir) => {
      calls.push({ op: 'rmTree', dir });
      return inner.rmTree(dir);
    },
  };
  return { ops, calls };
}

function fsError(code: string): Error {
  return Object.assign(new Error(`${code}: injected failure`), { code });
}

async function packError(promise: Promise<unknown>): Promise<PackError> {
  try {
    await promise;
  } catch (error) {
    expect(error).toBeInstanceOf(PackError);
    return error as PackError;
  }
  throw new Error('writePack resolved; a PackError was expected');
}

function expectPackFiles(packDir: string): void {
  const files = listTree(packDir).filter((e) => e.kind === 'file');
  expect(files.map((e) => e.path)).toEqual(FILES.map((f) => f.path));
  for (const f of FILES) {
    expect(Buffer.from(fs.readFileSync(path.join(packDir, ...f.path.split('/'))))).toEqual(Buffer.from(f.bytes));
  }
  expect(listTree(packDir).filter((e) => e.kind !== 'file').map((e) => e.path)).toEqual(['examples']);
}

describe('writePack (PD4)', () => {
  const tmp = useTempDir('krate-demo-p8-write-pack-');

  it('writes every file under <parent>/<pluginId>-authoring-pack in order', async () => {
    const parent = tmp.path;
    const { ops, calls } = recording();

    const packDir = await writePack(parent, PLUGIN_ID, FILES, ops);

    expect(packDir).toBe(path.join(parent, PACK_NAME));
    expectPackFiles(packDir);
    expect(fs.readdirSync(parent)).toEqual([PACK_NAME]);

    expect(calls).toHaveLength(3 + FILES.length + 1);
    expect(calls[0]).toEqual({ op: 'mkdir', dir: parent, recursive: true });
    const stagingCall = calls[1];
    if (stagingCall?.op !== 'mkdir') throw new Error(`second call is ${String(stagingCall?.op)}, not mkdir`);
    expect(stagingCall.recursive).toBe(false);
    expect(path.dirname(stagingCall.dir)).toBe(parent);
    expect(path.basename(stagingCall.dir)).toMatch(STAGING_NAME);
    const staging = stagingCall.dir;
    expect(calls[2]).toMatchObject({ op: 'mkdir', dir: path.join(staging, 'examples') });
    expect(calls.slice(3, 3 + FILES.length)).toEqual(
      FILES.map((f) => ({
        op: 'writeFile',
        file: path.join(staging, ...f.path.split('/')),
        data: Buffer.from(f.bytes),
      })),
    );
    expect(calls[3 + FILES.length]).toEqual({ op: 'rename', from: staging, to: packDir });
  });

  it('creates a missing parent', async () => {
    const parent = path.join(tmp.path, 'a', 'b');
    expect(fs.existsSync(path.join(tmp.path, 'a'))).toBe(false);

    const packDir = await writePack(parent, PLUGIN_ID, FILES);

    expect(packDir).toBe(path.join(parent, PACK_NAME));
    expectPackFiles(packDir);
    expect(fs.readdirSync(parent)).toEqual([PACK_NAME]);
  });

  it('retries a transient rename', async () => {
    const parent = tmp.path;
    let failures = 0;
    const { ops, calls } = recording({
      ...nodePackFsOps,
      rename: (from, to) => {
        if (failures < 2) {
          failures += 1;
          return Promise.reject(fsError('EPERM'));
        }
        return nodePackFsOps.rename(from, to);
      },
    });

    const packDir = await writePack(parent, PLUGIN_ID, FILES, ops);

    expectPackFiles(packDir);
    expect(fs.readdirSync(parent)).toEqual([PACK_NAME]);
    expect(calls.filter((c) => c.op === 'rename')).toHaveLength(3);
  });

  it('refuses E_PACK_EXISTS when the pack appears before the rename', async () => {
    const parent = tmp.path;
    const packDir = path.join(parent, PACK_NAME);
    let planted: ReturnType<typeof listTree> | undefined;
    const ops: PackFsOps = {
      ...nodePackFsOps,
      rename: (from, to) => {
        if (planted === undefined) {
          fs.mkdirSync(packDir);
          fs.writeFileSync(path.join(packDir, 'keep.txt'), 'planted\n');
          planted = listTree(packDir);
        }
        return nodePackFsOps.rename(from, to); // onto an existing directory: EPERM on Windows (PD4)
      },
    };

    const error = await packError(writePack(parent, PLUGIN_ID, FILES, ops));

    expect(error.code).toBe('E_PACK_EXISTS');
    expect(error.message).toContain(PACK_NAME);
    expect(listTree(packDir)).toEqual(planted);
    expect(fs.readdirSync(parent)).toEqual([PACK_NAME]);
  });

  it.each([
    ['the first writeFile', 'writeFile', 1, 'AUTHORING.md'],
    ['the last writeFile', 'writeFile', FILES.length, 'examples/a.json'],
    ['mkdir of examples', 'mkdir', 3, 'examples'],
    ['rename failing with EIO five times', 'rename', 1, 'rename'],
  ] as const)('removes staging on a failed write: %s', async (_label, failing, failingCall, named) => {
    const parent = tmp.path;
    const counts = { mkdir: 0, writeFile: 0, rename: 0 };
    const ops: PackFsOps = {
      ...nodePackFsOps,
      mkdir: (dir, options) => {
        counts.mkdir += 1;
        if (failing === 'mkdir' && counts.mkdir === failingCall) return Promise.reject(fsError('EIO'));
        return nodePackFsOps.mkdir(dir, options);
      },
      writeFile: (file, data) => {
        counts.writeFile += 1;
        if (failing === 'writeFile' && counts.writeFile === failingCall) return Promise.reject(fsError('EIO'));
        return nodePackFsOps.writeFile(file, data);
      },
      rename: (from, to) => {
        counts.rename += 1;
        if (failing === 'rename' && counts.rename <= 5) return Promise.reject(fsError('EIO'));
        return nodePackFsOps.rename(from, to);
      },
    };

    const error = await packError(writePack(parent, PLUGIN_ID, FILES, ops));

    expect(error.code).toBe('E_WRITE_FAILED');
    expect(error.message).toContain(named);
    expect(error.message).toContain('EIO');
    expect(fs.readdirSync(parent)).toEqual([]);
  });
});
