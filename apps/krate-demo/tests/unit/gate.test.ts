// SC-004, FR-050, FR-051, FR-055, PD11, PD20 (specs/krate-demo-phase7/plan.md section 7.2 `gate.test.ts` row; tasks.md
// T059): only an issued ValidatedDemo compiles, and only while the file on disk still has the validated bytes and the
// run uses the validated configuration; the facts it was validated under are bound and cannot change after issue.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompileOptions } from '../../src/engine/compile.ts';
import { EngineError } from '../../src/engine/errors.ts';
import type { EngineErrorName } from '../../src/engine/errors.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidatedDemo, ValidationContext } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import type { PluginFacts, RunConfiguration } from '../../src/validator/host-profile.ts';
import { EXAMPLE_DIR, demoBytes, exampleContext, oneSegmentFile } from '../helpers/demo-files.ts';
import { stripComments } from '../helpers/strip-comments.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const tmp = useTempDir('krate-demo-p7-gate-');

const set = (parameterId: string, value: number): unknown => ({ type: 'set_parameter', parameterId, value });
const ramp = (parameterId: string, value: number, rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId, value, rampDurationMs });
const note = (n: number, durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs });
const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });

/**
 * A valid file: a set and a ramp of `filter.cutoff` (the parameter case (f) removes from the snapshot on disk), a note
 * at 0 released at 500 ms, and a marker at 2000 ms (holdable only when the release ends by then: under a 1000 ms tail,
 * not under the 2000 ms allowance), in a 3000 ms segment.
 */
function exampleFile(pitch = 60): Uint8Array {
  return demoBytes(oneSegmentFile([
    set('filter.cutoff', 0.3), ramp('filter.cutoff', 0.9, 1000), note(pitch, 500), wait(2000), marker('settled'), wait(1000),
  ]));
}

function facts(tailSamples?: string): PluginFacts {
  return {
    buses: { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1 },
    ...(tailSamples === undefined ? {} : { tailSamples }),
  };
}

function validated(bytes: Uint8Array, context: ValidationContext = exampleContext()): ValidatedDemo {
  const result = validateDemo(bytes, context);
  expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (result.validated === undefined) throw new Error('the file was not issued a ValidatedDemo');
  return result.validated;
}

/** The demo file of the current test's temp directory. */
function demoPath(): string {
  return path.join(tmp.path, 'demo.json');
}

function options(overrides?: Partial<CompileOptions>): CompileOptions {
  return { demoFilePath: demoPath(), sampleRate: 48000, blockSize: 256, ...overrides };
}

async function refusal(promise: Promise<unknown>): Promise<EngineErrorName> {
  const error: unknown = await promise.then(() => undefined, (e: unknown) => e);
  if (!(error instanceof EngineError)) throw new Error(`expected an EngineError, got ${String(error)}`);
  return error.name_;
}

describe('SC-004 the gate', () => {
  it('SC-004 (a) an issued ValidatedDemo with the file unchanged compiles', async () => {
    const bytes = exampleFile();
    fs.writeFileSync(demoPath(), bytes);
    const v = validated(bytes);
    const compiled = await compile(v, options());
    expect(compiled.demoSha256).toBe(sha256Hex(bytes));
    expect(compiled.snapshotSha256).toBe(v.snapshotSha256);
    expect(compiled.segments.map((s) => s.id)).toEqual(['intro']);
  });

  it('SC-004 (b) one byte flipped after validation: demo_file_changed', async () => {
    const bytes = exampleFile();
    fs.writeFileSync(demoPath(), bytes);
    const v = validated(bytes);
    const flipped = new Uint8Array(bytes);
    const at = flipped.indexOf(0x33); // the first '3' (a digit of targetDurationMs): '4' keeps the JSON well formed
    expect(at).toBeGreaterThan(0);
    flipped[at] = 0x34;
    fs.writeFileSync(demoPath(), flipped);
    expect(await refusal(compile(v, options()))).toBe('demo_file_changed');
  });

  it('SC-004 (c) replaced by another valid file: demo_file_changed', async () => {
    const bytes = exampleFile();
    fs.writeFileSync(demoPath(), bytes);
    const v = validated(bytes);
    const other = exampleFile(62);
    validated(other); // the replacement is itself valid
    fs.writeFileSync(demoPath(), other);
    expect(await refusal(compile(v, options()))).toBe('demo_file_changed');
  });

  it('SC-004 (d) rewritten with the same bytes: compiles', async () => {
    const bytes = exampleFile();
    fs.writeFileSync(demoPath(), bytes);
    const v = validated(bytes);
    const first = await compile(v, options());
    fs.rmSync(demoPath());
    fs.writeFileSync(demoPath(), new Uint8Array(bytes));
    expect(await compile(v, options())).toEqual(first);
  });

  it('SC-004 (e) a hand-built copy of the fields is not_validated', async () => {
    const bytes = exampleFile();
    fs.writeFileSync(demoPath(), bytes);
    const v = validated(bytes);
    const copy = { ...v };
    expect(copy.demoSha256).toBe(v.demoSha256);
    expect(await refusal(compile(copy, options()))).toBe('not_validated');
  });

  it('PD20 not_validated comes before the run configuration and the file', async () => {
    const v = validated(exampleFile());
    const missing = path.join(tmp.path, 'absent', 'demo.json');
    expect(await refusal(compile({ ...v }, options({ demoFilePath: missing, sampleRate: 44100 })))).toBe('not_validated');
    // An issued one with both wrong: the configuration is refused before the missing file is read.
    expect(await refusal(compile(v, options({ demoFilePath: missing, sampleRate: 44100 })))).toBe('run_configuration_changed');
  });

  it('SC-004 (f) the snapshot on disk changed after validation: the same CompiledDemo as (a)', async () => {
    // The temp directory laid out as a project: demo.json and metadata/plugin-metadata.json (src/project/kinds.ts:53).
    const snapshotFile = path.join(tmp.path, 'metadata', 'plugin-metadata.json');
    fs.mkdirSync(path.dirname(snapshotFile));
    fs.copyFileSync(path.join(EXAMPLE_DIR, 'plugin-metadata.json'), snapshotFile);
    const bytes = exampleFile();
    fs.writeFileSync(demoPath(), bytes);
    const v = validated(bytes, exampleContext({
      snapshot: readSnapshot(snapshotFile), snapshotSha256: sha256Hex(fs.readFileSync(snapshotFile)),
    }));
    const before = await compile(v, options());

    const doc = JSON.parse(fs.readFileSync(snapshotFile, 'utf8')) as {
      authoring: { parameters: { id: string }[] }; adapter: { parameters: { semanticId: string }[] };
    };
    doc.authoring.parameters = doc.authoring.parameters.filter((p) => p.id !== 'filter.cutoff');
    doc.adapter.parameters = doc.adapter.parameters.filter((p) => p.semanticId !== 'filter.cutoff');
    fs.writeFileSync(snapshotFile, `${JSON.stringify(doc, null, 2)}\n`);
    expect(readSnapshot(snapshotFile).authoring.parameters.some((p) => p.id === 'filter.cutoff')).toBe(false);

    const after = await compile(v, options());
    expect(after).toEqual(before);
    expect(after.segments[0]?.transitions.map((t) => 'parameter' in t ? t.parameter : null))
      .toEqual(['filter.cutoff', 'filter.cutoff']);
  });

  it('SC-004 (g) another sample rate or block size: run_configuration_changed; the validated values compile', async () => {
    const bytes = exampleFile();
    fs.writeFileSync(demoPath(), bytes);
    const at48k = validated(bytes);
    expect(at48k.runConfiguration).toEqual({ sampleRate: 48000, blockSize: 256, channels: 'stereo' });
    expect(await refusal(compile(at48k, options({ sampleRate: 44100 })))).toBe('run_configuration_changed');
    expect(await refusal(compile(at48k, options({ blockSize: 512 })))).toBe('run_configuration_changed');
    await expect(compile(at48k, options())).resolves.toBeDefined();

    const at44k = validated(bytes, exampleContext({ runConfiguration: { sampleRate: 44100, blockSize: 512, channels: 'stereo' } }));
    expect(await refusal(compile(at44k, options()))).toBe('run_configuration_changed');
    const compiled = await compile(at44k, options({ sampleRate: 44100, blockSize: 512 }));
    expect(compiled.runConfiguration).toEqual({ sampleRate: 44100, blockSize: 512, channels: 'stereo' });
  });

  it('SC-004 (h) PD11: valid with a 2500 ms gap under the allowance; refused once a 3 s tail is known', () => {
    const bytes = demoBytes(oneSegmentFile([note(60, 1000), wait(1000 + 2500)]));
    const without = validateDemo(bytes, exampleContext());
    expect(without.report.valid).toBe(true);
    expect(without.validated).toBeDefined();

    const withTail = validateDemo(bytes, exampleContext({ pluginFacts: facts('144000') }));
    expect(withTail.report.valid).toBe(false);
    expect(withTail.validated).toBeUndefined();
    expect(withTail.report.findings.filter((f) => f.severity === 'error').map((f) => [f.ruleId, f.path]))
      .toEqual([['segment_not_ended', '/segments/0/actions/0']]);
  });

  it('SC-004 the bound facts cannot be changed after issue', async () => {
    const bytes = exampleFile();
    fs.writeFileSync(demoPath(), bytes);
    const rc: { sampleRate: number; blockSize: number; channels: RunConfiguration['channels'] } =
      { sampleRate: 48000, blockSize: 256, channels: 'stereo' };
    const pf: { buses: PluginFacts['buses']; tailSamples?: string } = facts('48000'); // a 1000 ms tail at 48 kHz
    const v = validated(bytes, exampleContext({ runConfiguration: rc, pluginFacts: pf }));
    const before = await compile(v, options());
    expect(before.segments[0]?.markers.map((m) => m.holdable)).toEqual([true]); // 500 + 1000 <= 2000

    rc.sampleRate = 50000;
    pf.tailSamples = '480000'; // 10 s: the marker would not be holdable under it
    expect(await refusal(compile(v, options({ sampleRate: 50000 })))).toBe('run_configuration_changed');
    const after = await compile(v, options());
    expect(after.segments).toEqual(before.segments);
    expect(after.runConfiguration).toEqual({ sampleRate: 48000, blockSize: 256, channels: 'stereo' });
    expect(Object.isFrozen(v.runConfiguration)).toBe(true);
    expect(Object.isFrozen(v.pluginFacts)).toBe(true);
    expect(v.pluginFacts?.tailSamples).toBe('48000');
    expect(() => {
      (DEFAULT_RUN_CONFIGURATION as { sampleRate: number }).sampleRate = 44100;
    }).toThrow(TypeError);
    expect(DEFAULT_RUN_CONFIGURATION.sampleRate).toBe(48000);
  });
});

describe('FR-051 compile reads only the demo file', () => {
  it('src/engine/compile.ts has exactly one file read call, of options.demoFilePath', () => {
    const file = fileURLToPath(new URL('../../src/engine/compile.ts', import.meta.url));
    const code = stripComments(fs.readFileSync(file, 'utf8'));
    const calls = [...code.matchAll(/\b(readFile|readFileSync|createReadStream|open|opendir|readdir)\s*\(([^()]*)\)/g)]
      .map((m) => [m[1], (m[2] ?? '').trim()]);
    expect(calls).toEqual([['readFile', 'options.demoFilePath']]);
    // Any other spelling of those calls (with a nested argument) would escape the pattern above.
    expect(code.match(/\b(?:readFile|readFileSync|createReadStream|open|opendir|readdir)\s*\(/g)).toHaveLength(1);
  });
});
