// The input seams `export-pack` shares with `validate` (specs/krate-demo-phase8/plan.md PD3; tasks.md T012; amended
// FR-002): `requireCurrentInputs` is exported and refuses with validate's codes and wording, and `failureLine` names a
// PackError's code under 'export-pack' while keeping the ProjectError and MetadataError forms.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { PackError } from '../../src/authoring/errors.ts';
import { failureLine, requireCurrentInputs } from '../../src/cli/validation-inputs.ts';
import { MetadataError } from '../../src/metadata/errors.ts';
import { ProjectError } from '../../src/project/index.ts';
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
