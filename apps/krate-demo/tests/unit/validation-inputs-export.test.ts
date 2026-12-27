// The input seams `export-pack` shares with `validate` (specs/krate-demo-phase8/plan.md PD3; tasks.md T012; amended
// FR-002): `requireCurrentInputs` is exported and refuses with validate's codes and wording, and `failureLine` names a
// PackError's code under 'export-pack' while keeping the ProjectError and MetadataError forms.
// The seams `catalog-diff` shares with it (specs/krate-demo-phase22/plan.md section 3.6, PD11; tasks.md T039):
// `contextOf` and `runConfigurationOf`.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { PackError } from '../../src/authoring/errors.ts';
import {
  contextOf, failureLine, loadValidationInputs, requireCurrentInputs, runConfigurationOf,
} from '../../src/cli/validation-inputs.ts';
import { MetadataError } from '../../src/metadata/errors.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { ProjectError } from '../../src/project/index.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import type { RunConfiguration } from '../../src/validator/host-profile.ts';
import { presentationContext } from '../helpers/demo-files.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-p8-validation-inputs-');

async function rejection(promise: Promise<unknown>): Promise<ProjectError> {
  try {
    await promise;
  } catch (error) {
    if (error instanceof ProjectError) return error;
    throw error;
  }
  throw new Error('expected a ProjectError, the promise resolved');
}

describe('requireCurrentInputs (PD3)', () => {
  it('requireCurrentInputs is exported and refuses as validate does', async () => {
    const unrecorded = await buildFixtureProject(path.join(temp.path, 'none'), { record: 'none' });
    const notRecorded = await rejection(requireCurrentInputs(unrecorded.pm));
    expect(notRecorded.code).toBe('E_INPUT_NOT_RECORDED');
    expect(notRecorded.subject).toBe('plugin-build');
    expect(notRecorded.message).toContain('plugin-build');

    const changed = await buildFixtureProject(path.join(temp.path, 'changed'));
    const file = changed.absPathOf('plugin-metadata');
    const bytes = fs.readFileSync(file);
    const last = bytes.length - 1;
    bytes[last] = bytes[last] === 0x20 ? 0x0a : 0x20; // one byte changed, the length kept
    fs.writeFileSync(file, bytes);
    const notCurrent = await rejection(requireCurrentInputs(changed.pm));
    expect(notCurrent.code).toBe('E_INPUT_NOT_CURRENT');
    expect(notCurrent.subject).toBe('plugin-metadata');
    expect(notCurrent.message).toMatch(/run krate-demo metadata first$/);

    const current = await buildFixtureProject(path.join(temp.path, 'current'));
    await expect(requireCurrentInputs(current.pm)).resolves.toBeUndefined();
  });
});

describe('contextOf (Phase 22 PD11)', () => {
  const RUN_44100: RunConfiguration = { ...DEFAULT_RUN_CONFIGURATION, sampleRate: 44100 };
  const documents = presentationContext();
  const PRESENTATION = {
    schema: documents.presentationSchema,
    capabilities: documents.presentationCapabilities,
  } as NonNullable<Snapshot['presentation']>;

  it.each([
    ['without the Presentation API, no run configuration', undefined, undefined],
    ['without the Presentation API, 44100 Hz', undefined, RUN_44100],
    ['with the Presentation API, 44100 Hz', PRESENTATION, RUN_44100],
  ])('is the context loadValidationInputs builds, member for member: %s', async (_name, presentation, runConfiguration) => {
    const fix = await buildFixtureProject(temp.path, {
      snapshot: (s) => (presentation === undefined ? s : { ...s, presentation }),
    });
    const io = { cwd: temp.path, env: fix.env, stdout: () => undefined, stderr: () => undefined };
    const { context } = await loadValidationInputs(
      fix.dir, io, runConfiguration === undefined ? undefined : { runConfiguration },
    );
    const snapshotSha256 = sha256Hex(fs.readFileSync(fix.absPathOf('plugin-metadata')));

    const built = contextOf(fix.snapshot(), snapshotSha256, runConfiguration);
    expect(built).toStrictEqual(context);
    // The test's own reading of the members, so that both sides cannot be wrong alike.
    expect(built).toStrictEqual({
      snapshot: fix.snapshot(),
      snapshotSha256,
      pluginBuild: { pluginVersion: '1.0.0', bundleSha256: '1'.repeat(64) },
      runConfiguration: runConfiguration ?? DEFAULT_RUN_CONFIGURATION,
      ...(presentation === undefined ? {} : {
        presentationSchema: presentation.schema,
        presentationCapabilities: presentation.capabilities,
      }),
    });
  });
});

describe('runConfigurationOf (Phase 22 PD11; Phase 10 FR-009, FR-010)', () => {
  const write = (value: unknown): string => {
    const file = path.join(temp.path, 'run-configuration.json');
    fs.writeFileSync(file, `${JSON.stringify(value, null, 2)}\n`);
    return file;
  };
  const capture = { videoSize: { width: 1280, height: 720 } };

  it('no file: undefined', async () => {
    await expect(runConfigurationOf(temp.path)).resolves.toBeUndefined();
  });

  it('a valid file: its `process`', async () => {
    const processMember = { sampleRate: 44100, blockSize: 512, channels: 'stereo' };
    write({ schemaVersion: 1, process: processMember, capture });
    await expect(runConfigurationOf(temp.path)).resolves.toEqual(processMember);
  });

  it('an invalid file: E_RUN_CONFIGURATION with the file and the pointer', async () => {
    const file = write({ schemaVersion: 1, process: DEFAULT_RUN_CONFIGURATION, capture, audibleWindowMs: -1 });
    const error = await rejection(runConfigurationOf(temp.path));
    expect(error.code).toBe('E_RUN_CONFIGURATION');
    expect(error.subject).toBe(file);
    expect(error.message.startsWith(`${file}: /audibleWindowMs: `)).toBe(true);
  });
});

describe('failureLine (PD3)', () => {
  it("failureLine names a PackError's code", () => {
    expect(failureLine('export-pack', new PackError('E_PACK_EXISTS', 'x exists'))).toBe(
      'krate-demo export-pack: E_PACK_EXISTS: x exists\n',
    );
    expect(failureLine('export-pack', new ProjectError('E_INPUT_NOT_CURRENT', 'y is modified\n'))).toBe(
      'krate-demo export-pack: E_INPUT_NOT_CURRENT: y is modified\n',
    );
    expect(failureLine('export-pack', new MetadataError('snapshot_invalid', 'z is not JSON'))).toBe(
      'krate-demo export-pack: snapshot_invalid: z is not JSON\n',
    );
    expect(failureLine('validate', new ProjectError('E_INPUT_NOT_RECORDED', 'plugin-build is not recorded'))).toBe(
      'krate-demo validate: E_INPUT_NOT_RECORDED: plugin-build is not recorded\n',
    );
    expect(failureLine('validate', new Error('plain'))).toBe('krate-demo validate: plain\n');
  });
});
