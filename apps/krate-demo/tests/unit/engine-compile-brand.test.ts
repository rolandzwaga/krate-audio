// compile brands and freezes its result (specs/krate-demo-phase10/plan.md section 3.1 PD22 and section 3.12 row
// `compile.ts`; tasks.md T016; spec R11, SC-023's "compile's result is frozen" and the brand half of "a compile seam
// returning a hand-built CompiledDemo is refused"). The Profundum fixture is compiled as tests/unit/compile.test.ts
// (SC-012) does.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { compile, compiledFrom } from '../../src/engine/compile.ts';
import type { CompiledDemo } from '../../src/engine/compile.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidatedDemo } from '../../src/validator/gate.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';

const dir = path.join(DEMO_FILES_DIR, 'profundum');
const snapshotFile = path.join(dir, 'plugin-metadata.json');
const demoFilePath = path.join(dir, 'demo.json');
const options = { demoFilePath, sampleRate: 48000, blockSize: 256 } as const;

/** A fresh ValidatedDemo of the Profundum fixture's bytes at 48 kHz, block 256. */
function validated(): ValidatedDemo {
  const snapshot = readSnapshot(snapshotFile);
  const result = validateDemo(new Uint8Array(fs.readFileSync(demoFilePath)), {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(snapshotFile)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    runConfiguration: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
  });
  expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (result.validated === undefined) throw new Error('not issued');
  return result.validated;
}

/** Runs `write` and returns what it threw (ES modules are strict: a write into a frozen object throws). */
function thrown(write: () => void): unknown {
  try {
    write();
  } catch (e: unknown) {
    return e;
  }
  return undefined;
}

describe('PD22 compile brands its result', () => {
  it('compiledFrom of the result is the very ValidatedDemo passed', async () => {
    const v = validated();
    const result = await compile(v, options);
    expect(compiledFrom(result)).toBe(v);
  });

  it('compiledFrom of a structural clone and of {} is undefined', async () => {
    const result = await compile(validated(), options);
    const clone = structuredClone<CompiledDemo>(result);
    expect(clone).toEqual(result);
    expect(compiledFrom(clone)).toBeUndefined();
    expect(compiledFrom({})).toBeUndefined();
    expect(compiledFrom(undefined)).toBeUndefined();
    expect(compiledFrom(null)).toBeUndefined();
  });

  it('a second ValidatedDemo of the same bytes brands its own result', async () => {
    const first = validated();
    const second = validated();
    expect(second).not.toBe(first);
    const a = await compile(first, options);
    const b = await compile(second, options);
    expect(compiledFrom(a)).toBe(first);
    expect(compiledFrom(b)).toBe(second);
    expect(compiledFrom(b)).not.toBe(first);
  });
});

describe('PD22 compile freezes its result', () => {
  it('a write into a nested member throws TypeError', async () => {
    const result = await compile(validated(), options);
    const segment = result.segments.find((s) => s.transitions.length > 0);
    const withMidi = result.segments.find((s) => s.midi.length > 0);
    const withMarker = result.segments.find((s) => s.markers.length > 0);
    if (segment === undefined || withMidi === undefined || withMarker === undefined) {
      throw new Error('the Profundum fixture lacks a transition, a MIDI form or a marker');
    }
    const writable = (o: object): Record<string, unknown> => o as Record<string, unknown>;

    expect(thrown(() => { writable(result).demoSha256 = 'x'; })).toBeInstanceOf(TypeError);
    expect(thrown(() => { (result.segments as unknown[]).push({}); })).toBeInstanceOf(TypeError);
    expect(thrown(() => { writable(result.segments[0] ?? {}).durationMs = 1; })).toBeInstanceOf(TypeError);
    expect(thrown(() => { writable(segment.transitions[0] ?? {}).atMs = 1; })).toBeInstanceOf(TypeError);
    expect(thrown(() => { writable(withMidi.midi[0] ?? {}).atMs = 1; })).toBeInstanceOf(TypeError);
    expect(thrown(() => { writable(withMarker.markers[0] ?? {}).sample = 1; })).toBeInstanceOf(TypeError);
    expect(thrown(() => { writable(segment.dry.params[0] ?? {}).sample = '1'; })).toBeInstanceOf(TypeError);
    expect(thrown(() => { writable(segment.entry).presetId = 'x'; })).toBeInstanceOf(TypeError);
    expect(Object.isFrozen(withMidi.midi[0])).toBe(true);
  });
});
