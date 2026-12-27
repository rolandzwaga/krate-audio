// Plugin identity and version (specs/krate-demo-phase7/spec.md DS14, FR-022, SC-007; plan section 3.10; tasks.md T050
// and correction 7): `pluginId` against the catalog's plugin ID, `pluginVersion` against the plugin build's version as
// dotted integers with missing components 0.

import { describe, expect, it } from 'vitest';

import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationResult } from '../../src/validator/gate.ts';
import { compareVersions } from '../../src/validator/semantic-identity.ts';
import { demoBytes, exampleContext, examplePluginBuild, oneSegmentFile } from '../helpers/demo-files.ts';

/** A file valid under the full validator (validator-intake.test.ts VALID) with the given top-level members. */
function fileWith(top: Record<string, unknown>): Uint8Array {
  return demoBytes(oneSegmentFile(
    [
      { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 500 },
      { type: 'wait', durationMs: 3000 },
    ],
    { top },
  ));
}

/** Validates a file of `fileVersion` against a build of `buildVersion` (the example's bundle hash). */
function versionRun(fileVersion: string, buildVersion: string): ValidationResult {
  const pluginBuild = { ...examplePluginBuild(), pluginVersion: buildVersion };
  return validateDemo(fileWith({ pluginVersion: fileVersion }), exampleContext({ pluginBuild }));
}

function identityOf(result: ValidationResult) {
  const ids = new Set(['plugin_mismatch', 'plugin_version_incompatible', 'plugin_version_differs']);
  return result.report.findings.filter((f) => ids.has(f.ruleId));
}

describe('DS14 plugin version', () => {
  it('SC-007 2.0.0.0 against 1.1.3.1', () => {
    const result = versionRun('2.0.0.0', '1.1.3.1');
    const found = identityOf(result);
    expect(found.map((f) => `${f.ruleId} ${f.severity} ${f.path}`)).toEqual([
      'plugin_version_incompatible error /pluginVersion',
    ]);
    expect(found[0]?.message).toContain('2.0.0.0');
    expect(found[0]?.message).toContain('1.1.3.1');
    expect(found[0]?.value).toBe('2.0.0.0');
    expect(result.report.valid).toBe(false);
    expect(result.validated).toBeUndefined();
  });

  it('a newer file version with the same first component is incompatible', () => {
    const found = identityOf(versionRun('1.2.1.0', '1.2.0.0'));
    expect(found.map((f) => `${f.ruleId} ${f.path}`)).toEqual(['plugin_version_incompatible /pluginVersion']);
    expect(found[0]?.message).toContain('1.2.1.0');
    expect(found[0]?.message).toContain('1.2.0.0');
  });

  it('an older file version with the same first component is a warning', () => {
    const result = versionRun('1.1.9.0', '1.2.0.0');
    const found = identityOf(result);
    expect(found.map((f) => `${f.ruleId} ${f.severity} ${f.path}`)).toEqual([
      'plugin_version_differs warning /pluginVersion',
    ]);
    expect(found[0]?.message).toContain('1.1.9.0');
    expect(found[0]?.message).toContain('1.2.0.0');
    expect(result.report.valid).toBe(true);
  });

  it('missing components count as 0: 1.2 against 1.2.0.0 is no finding', () => {
    expect(identityOf(versionRun('1.2', '1.2.0.0'))).toEqual([]);
  });

  it('components compare as integers, not as text: 1.10 is newer than 1.9', () => {
    expect(identityOf(versionRun('1.10.0.0', '1.9.0.0')).map((f) => f.ruleId)).toEqual(['plugin_version_incompatible']);
    expect(identityOf(versionRun('1.9.0.0', '1.10.0.0')).map((f) => f.ruleId)).toEqual(['plugin_version_differs']);
  });

  it('an older file version with another first component is incompatible', () => {
    expect(identityOf(versionRun('0.9.0.0', '1.2.0.0')).map((f) => f.ruleId)).toEqual(['plugin_version_incompatible']);
  });
});

describe('compareVersions (specs/krate-demo-phase22/plan.md section 3.6 step 2)', () => {
  it('compares two version texts by component as integers', () => {
    expect(compareVersions('1.1.3.1', '1.10.0.0')).toBeLessThan(0);
    expect(compareVersions('1.10.0.0', '1.1.3.1')).toBeGreaterThan(0);
    expect(compareVersions('1.1.3.1', '1.1.3.1')).toBe(0);
  });

  it('a version with fewer parts: the missing ones are 0', () => {
    expect(compareVersions('1.2', '1.2.0.0')).toBe(0);
    expect(compareVersions('1.2', '1.2.0.1')).toBeLessThan(0);
    expect(compareVersions('1.2.0.1', '1.2')).toBeGreaterThan(0);
  });
});

describe('DS14 plugin identity', () => {
  it('plugin_mismatch names the catalog plugin ID in allowed', () => {
    const result = validateDemo(fileWith({ pluginId: 'other_synth' }), exampleContext());
    const found = identityOf(result);
    expect(found).toHaveLength(1);
    expect(found[0]?.ruleId).toBe('plugin_mismatch');
    expect(found[0]?.path).toBe('/pluginId');
    expect(found[0]?.value).toBe('other_synth');
    expect(found[0]?.allowed).toEqual({ values: ['example_synth'] });
    expect(found[0]?.message).toContain('other_synth');
    expect(found[0]?.message).toContain('example_synth');
    expect(result.report.valid).toBe(false);
  });

  it('the matching plugin ID and version give no identity finding', () => {
    expect(identityOf(validateDemo(fileWith({}), exampleContext()))).toEqual([]);
  });
});
