// The run configuration reader (specs/krate-demo-phase10/spec.md DS3, FR-009, FR-010's reader, FR-011's data, FR-069,
// FR-074; plan sections 3.2, 4.1 and 4.7; tasks.md T030 and correction 2): missing / unreadable / invalid refusals with
// their JSON Pointers, the version check before the schema, the capture rules of resolveConfiguration, the defaults,
// the raw-bytes hash, and SC-026's `refuses -1 / 1.5 / "250"` and `audibleWindowMs stays out of the demo-file contract`.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { describe, expect, it } from 'vitest';

import { RUN_CONFIGURATION_FILE, readRunConfiguration } from '../../src/engine/run-configuration.ts';
import type { RunConfigurationRead } from '../../src/engine/run-configuration.ts';
import { nodeEngineFs } from '../../src/engine/fs.ts';
import type { EngineFs } from '../../src/engine/fs.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const PACKAGE_DIR = fileURLToPath(new URL('../..', import.meta.url));
const tmp = useTempDir('krate-demo-p10-runcfg-');

const SEEDS = [{ relativePath: 'settings/editor.json', content: '{"lastOpened":0}', sessionStartKeys: ['lastOpened'] }];
const ZOOM_SEED = { relativePath: 'settings/zoom.json', key: 'zoom', steps: [1, 1.25, 1.5, 2] };

function base(): Record<string, unknown> {
  return {
    schemaVersion: 1,
    process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
    capture: { videoSize: { width: 1280, height: 720 } },
  };
}

function configPath(): string {
  return path.join(tmp.path, RUN_CONFIGURATION_FILE);
}

function writeBytes(bytes: string | Uint8Array): void {
  fs.writeFileSync(configPath(), bytes);
}

function writeJson(value: unknown): void {
  writeBytes(`${JSON.stringify(value, null, 2)}\n`);
}

function refused(read: RunConfigurationRead): Extract<RunConfigurationRead, { ok: false }> {
  if (read.ok) throw new Error(`expected a refusal, got ${JSON.stringify(read)}`);
  return read;
}

describe('readRunConfiguration refusals (FR-009, FR-069)', () => {
  it('missing: ENOENT names the path', async () => {
    const read = refused(await readRunConfiguration(tmp.path));
    expect(read.reason).toBe('missing');
    expect(read.path).toBe(configPath());
    expect(read.pointer).toBeUndefined();
  });

  it('unreadable: a directory at the path', async () => {
    fs.mkdirSync(configPath());
    const read = refused(await readRunConfiguration(tmp.path));
    expect(read.reason).toBe('unreadable');
    expect(read.path).toBe(configPath());
  });

  it('invalid at pointer "" for non-JSON', async () => {
    writeBytes('{ "schemaVersion": 1, ');
    const read = refused(await readRunConfiguration(tmp.path));
    expect(read).toMatchObject({ reason: 'invalid', pointer: '', path: configPath() });
  });

  it('invalid at pointer "" for invalid UTF-8', async () => {
    const json = Buffer.from(JSON.stringify({ ...base(), note: 'x' }), 'utf8');
    const bad = Buffer.concat([json.subarray(0, json.length - 3), Buffer.from([0xc3, 0x28]), json.subarray(json.length - 3)]);
    writeBytes(bad);
    const read = refused(await readRunConfiguration(tmp.path));
    expect(read).toMatchObject({ reason: 'invalid', pointer: '' });
  });

  it('invalid at pointer "" for a JSON value that is not an object', async () => {
    writeJson([1]);
    expect(refused(await readRunConfiguration(tmp.path))).toMatchObject({ reason: 'invalid', pointer: '' });
  });

  it('schemaVersion 2 is refused at /schemaVersion by name, before the schema runs', async () => {
    // Also schema-invalid (no process, an unknown member): the version check must answer first.
    writeJson({ schemaVersion: 2, capture: { videoSize: { width: 1280, height: 720 } }, extra: true });
    const read = refused(await readRunConfiguration(tmp.path));
    expect(read).toMatchObject({ reason: 'invalid', pointer: '/schemaVersion' });
    expect(read.message).toMatch(/\b2\b/);
    expect(read.message).toContain('1');
  });

  it('a missing schemaVersion is refused at /schemaVersion', async () => {
    const value = base();
    delete value['schemaVersion'];
    writeJson(value);
    expect(refused(await readRunConfiguration(tmp.path))).toMatchObject({ reason: 'invalid', pointer: '/schemaVersion' });
  });

  it.each([[-1], [1.5], ['250']])('refuses -1 / 1.5 / "250": audibleWindowMs %j at /audibleWindowMs (SC-026)',
    async (value) => {
      writeJson({ ...base(), audibleWindowMs: value });
      const read = refused(await readRunConfiguration(tmp.path));
      expect(read).toMatchObject({ reason: 'invalid', pointer: '/audibleWindowMs' });
    });

  it('retries 4 is refused at /retries', async () => {
    writeJson({ ...base(), retries: 4 });
    expect(refused(await readRunConfiguration(tmp.path))).toMatchObject({ reason: 'invalid', pointer: '/retries' });
  });

  it('a schema error names the first error\'s instancePath', async () => {
    writeJson({ ...base(), process: { sampleRate: 48000, blockSize: 0, channels: 'stereo' } });
    expect(refused(await readRunConfiguration(tmp.path))).toMatchObject({ reason: 'invalid', pointer: '/process/blockSize' });
  });

  it('an unknown capture member is refused by resolveConfiguration at /capture/<key>', async () => {
    writeJson({ ...base(), capture: { videoSize: { width: 1280, height: 720 }, regionMode: 'window' } });
    const read = refused(await readRunConfiguration(tmp.path));
    expect(read).toMatchObject({ reason: 'invalid', pointer: '/capture/regionMode' });
    expect(read.message).toContain('regionMode');
  });

  it('an out-of-range capture.frameRate is refused by resolveConfiguration at /capture/frameRate', async () => {
    writeJson({ ...base(), capture: { videoSize: { width: 1280, height: 720 }, frameRate: 120 } });
    const read = refused(await readRunConfiguration(tmp.path));
    expect(read).toMatchObject({ reason: 'invalid', pointer: '/capture/frameRate' });
    expect(read.message).toContain('120');
  });
});

describe('readRunConfiguration accepts (DS3, FR-011, FR-074)', () => {
  it('a valid file: retries 1 and audibleWindowMs 250 defaulted, seeds and zoomSeed by value, sha256 of the raw bytes',
    async () => {
      // Hand-formatted bytes, so a hash over a re-serialisation would differ from the hash of the file.
      const text = `{"schemaVersion":1,  "process": {"sampleRate":48000,"blockSize":256,"channels":"stereo"},\r\n`
        + `"capture":{"videoSize":{"width":1280,"height":720},"frameRate":30},\n`
        + `"seeds": ${JSON.stringify(SEEDS)}, "zoomSeed": ${JSON.stringify(ZOOM_SEED)} }`;
      writeBytes(text);
      const read = await readRunConfiguration(tmp.path);
      if (!read.ok) throw new Error(`refused: ${JSON.stringify(read)}`);
      expect(read.path).toBe(configPath());
      expect(read.sha256).toBe(createHash('sha256').update(Buffer.from(text, 'utf8')).digest('hex'));
      expect(read.configuration).toEqual({
        schemaVersion: 1,
        process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
        capture: { videoSize: { width: 1280, height: 720 }, frameRate: 30 },
        seeds: SEEDS,
        zoomSeed: ZOOM_SEED,
        retries: 1,
        audibleWindowMs: 250,
      });
    });

  it('given retries 0 and audibleWindowMs 0 are kept, and absent seeds stay absent', async () => {
    writeJson({ ...base(), retries: 0, audibleWindowMs: 0 });
    const read = await readRunConfiguration(tmp.path);
    if (!read.ok) throw new Error(`refused: ${JSON.stringify(read)}`);
    expect(read.configuration.retries).toBe(0);
    expect(read.configuration.audibleWindowMs).toBe(0);
    expect('seeds' in read.configuration).toBe(false);
    expect('zoomSeed' in read.configuration).toBe(false);
  });

  it('reads through the injected EngineFs', async () => {
    writeJson({ ...base(), audibleWindowMs: 600 });
    const reads: string[] = [];
    const counting: EngineFs = {
      ...nodeEngineFs,
      readFile: (p) => {
        reads.push(p);
        return nodeEngineFs.readFile(p);
      },
    };
    const read = await readRunConfiguration(tmp.path, counting);
    expect(read.ok && read.configuration.audibleWindowMs).toBe(600);
    expect(reads).toEqual([configPath()]);
  });
});

// Plan section 4.7 with tasks.md correction 2: the occurrences as found by `grep -n audibleWindowMs` at T030, by text.
const FORMAT_LINES: readonly string[] = [
  "| `feature_not_demonstrated` | warning | A segment names a feature in `featureIds`, but none of its actions changes one of the feature's related parameters while a note sounds within `audibleWindowMs`. | Change one of the feature's related parameters while a note sounds, or drop the feature from `featureIds`. |",
  "| `change_not_heard` | warning | A parameter change (an instant set, or a ramp's span) has no note sounding within `audibleWindowMs` before or after it. | Play a note around the change so it can be heard. |",
  '| `audibleWindowMs` | 1000 | How close, in milliseconds before or after, a sounding note must be for a change to count as heard. |',
  '"audibleWindowMs": 1000,',
];

const VALIDATOR_LINES: readonly (readonly [string, string])[] = [
  ['limits.ts', 'settleMs: 300, simultaneousParametersMax: 4, simultaneousWindowMs: 500, audibleWindowMs: 1000,'],
  ['quality.ts', '/** PD7: a change `[s, e]` is heard when a note sounds in `[s - audibleWindowMs, e + audibleWindowMs]`. */'],
  ['quality.ts', 'const w = LIMITS.audibleWindowMs;'],
  ['quality.ts', '`a note sounding between ${ms(c.startMs - LIMITS.audibleWindowMs)} and ${ms(c.endMs + LIMITS.audibleWindowMs)}`,'],
  ['quality.ts', '`no note sounds within ${ms(LIMITS.audibleWindowMs)} of the ${c.kind} of ${c.parameterId} `'],
  ['quality.ts', '+ ms(LIMITS.audibleWindowMs),'],
  ['quality.ts', '+ `${ms(LIMITS.audibleWindowMs)} of any of those changes`);'],
  ['rules.ts', "'A segment names a feature in `featureIds`, but none of its actions changes one of the feature\\'s related parameters while a note sounds within `audibleWindowMs`.',"],
  ['rules.ts', "'A parameter change (an instant set, or a ramp\\'s span) has no note sounding within `audibleWindowMs` before or after it.',"],
];

function linesWith(file: string, token: string): string[] {
  return fs.readFileSync(file, 'utf8').split(/\r?\n/).filter((l) => l.includes(token)).map((l) => l.trim());
}

/** Every `properties` key and `required` entry of a JSON Schema, at any depth. */
function schemaNames(node: unknown, out: string[] = []): string[] {
  if (Array.isArray(node)) {
    for (const item of node) schemaNames(item, out);
  } else if (typeof node === 'object' && node !== null) {
    for (const [key, value] of Object.entries(node as Record<string, unknown>)) {
      if (key === 'properties' && typeof value === 'object' && value !== null && !Array.isArray(value)) {
        out.push(...Object.keys(value));
      }
      if (key === 'required' && Array.isArray(value)) {
        for (const name of value) if (typeof name === 'string') out.push(name);
      }
      schemaNames(value, out);
    }
  }
  return out;
}

describe('audibleWindowMs stays out of the demo-file contract (SC-026, plan section 4.7)', () => {
  it('the demo-file schema has no audibleWindowMs member at any depth', () => {
    const schema: unknown = JSON.parse(fs.readFileSync(path.join(PACKAGE_DIR, 'contracts/demo-file/demo-file.schema.json'),
      'utf8'));
    const names = schemaNames(schema);
    expect(names.length).toBeGreaterThan(0);
    expect(names).not.toContain('audibleWindowMs');
  });

  it('FORMAT.md mentions audibleWindowMs only on the pinned validator-limit lines', () => {
    expect(linesWith(path.join(PACKAGE_DIR, 'authoring/FORMAT.md'), 'audibleWindowMs')).toEqual(FORMAT_LINES);
  });

  it('src/validator/ holds only the pinned validator-limit occurrences and never imports the run configuration', () => {
    const dir = path.join(PACKAGE_DIR, 'src/validator');
    const files = fs.readdirSync(dir).filter((f) => f.endsWith('.ts')).sort();
    const found: [string, string][] = [];
    for (const file of files) {
      for (const line of linesWith(path.join(dir, file), 'audibleWindowMs')) found.push([file, line]);
      const imports = linesWith(path.join(dir, file), 'run-configuration').filter((l) => /\b(import|from)\b/.test(l));
      expect(imports, file).toEqual([]);
    }
    expect(found).toEqual(VALIDATOR_LINES);
  });
});
