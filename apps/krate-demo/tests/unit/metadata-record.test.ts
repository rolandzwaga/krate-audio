// Recording the plugin-metadata kind checks the snapshot (specs/krate-demo-phase6/spec.md FR-052, FR-056, SC-010;
// plan PD8, section 7.2 row `metadata-record.test.ts`; tasks.md T026): JSON, schemaVersion 1 before the schema, the
// schema, then the build stamp against the current plugin-build entry's file, member for member. Every refusal leaves
// project.json byte-identical. Snapshots are written through the fixture's snapshot helper (minimalSnapshot()).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import { ProjectError } from '../../src/project/index.ts';
import type { ProjectErrorCode } from '../../src/project/index.ts';
import { buildFixtureProject } from '../helpers/fixture-project.ts';
import type { FixtureProject } from '../helpers/fixture-project.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

/** Runs the record of plugin-metadata, expects a ProjectError with `code` and project.json byte-identical. */
async function refusedUnchanged(f: FixtureProject, code: ProjectErrorCode): Promise<ProjectError> {
  const before = f.manifestBytes();
  let caught: unknown;
  try {
    await f.record('plugin-metadata');
  } catch (error) {
    caught = error;
  }
  expect(caught).toBeInstanceOf(ProjectError);
  const error = caught as ProjectError;
  expect(error.code, error.message).toBe(code);
  expect(error.subject).toBe('plugin-metadata');
  expect(f.manifestBytes()).toEqual(before);
  return error;
}

describe('FR-052 the plugin-metadata record check', () => {
  const temp = useTempDir();

  it('formatVersion is 1, the snapshot schemaVersion', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const entry = f.pm.entries().find((e) => e.kind === 'plugin-metadata');
    expect(entry?.formatVersion).toBe(1);
    const bytes = fs.readFileSync(f.absPathOf('plugin-metadata'));
    expect(entry?.sha256).toBe(createHash('sha256').update(bytes).digest('hex'));
  });

  it('recording a plugin-metadata file of version 2 names 2 and 1, before the schema', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    // The file breaks the schema too (an unknown member): the version is named, not the schema issue.
    f.writeSnapshot({ ...f.snapshot(), schemaVersion: 2, unknownMember: true });
    const error = await refusedUnchanged(f, 'E_PLUGIN_METADATA_VERSION');
    expect(error.message).toContain('found 2, this build reads 1');
    expect(error.message).not.toContain('additionalProperties');
  });

  it('not JSON is E_PLUGIN_METADATA_INVALID', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    f.writeArtifact('plugin-metadata', undefined, '{ "schemaVersion": 1, ');
    const error = await refusedUnchanged(f, 'E_PLUGIN_METADATA_INVALID');
    expect(error.message).toContain('not JSON');
  });

  it('a schema issue is E_PLUGIN_METADATA_INVALID naming every issue with its keyword and instance path', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const snapshot = f.snapshot();
    f.writeSnapshot({
      ...snapshot,
      plugin: { ...snapshot.plugin, index: 3 },
      adapter: { ...snapshot.adapter, parameters: [{ semanticId: 'output.gain', vstId: -1, title: 'Gain' }] },
    });
    const error = await refusedUnchanged(f, 'E_PLUGIN_METADATA_INVALID');
    expect(error.message).toContain('/plugin');
    expect(error.message).toContain('additionalProperties');
    expect(error.message).toContain('/adapter/parameters/0/vstId');
    expect(error.message).toContain('minimum');
  });

  it.each([
    ['module', (m: string) => ({ module: `${m}.other`, pluginVersion: '1.0.0', bundleSha256: '1'.repeat(64) })],
    ['pluginVersion', (m: string) => ({ module: m, pluginVersion: '1.0.1', bundleSha256: '1'.repeat(64) })],
    ['bundleSha256', (m: string) => ({ module: m, pluginVersion: '1.0.0', bundleSha256: '2'.repeat(64) })],
  ] as const)('build.%s differing from plugin-build is refused E_PLUGIN_METADATA_STAMP', async (member, build) => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const stamped = build(f.module);
    f.writeSnapshot({ ...f.snapshot(), build: stamped });
    const error = await refusedUnchanged(f, 'E_PLUGIN_METADATA_STAMP');
    expect(error.message).toContain(member);
    const recorded = JSON.parse(fs.readFileSync(f.absPathOf('plugin-build'), 'utf8')) as Record<string, string>;
    // Both values are named: the snapshot's and plugin-build's.
    expect(error.message).toContain(stamped[member]);
    expect(error.message).toContain(String(recorded[member]));
  });

  it('a snapshot recorded before plugin-build is refused E_PLUGIN_METADATA_STAMP naming it', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'none' });
    const error = await refusedUnchanged(f, 'E_PLUGIN_METADATA_STAMP');
    expect(error.message).toContain('plugin-build not recorded');
  });

  it('a snapshot whose build equals plugin-build records, after a rebuild re-recorded both', async () => {
    const f = await buildFixtureProject(temp.path, { record: 'roots' });
    const build = { module: f.module, pluginVersion: '1.0.2', bundleSha256: '4'.repeat(64) };
    f.writeArtifact('plugin-build', undefined, `${JSON.stringify({ schemaVersion: 1, ...build }, null, 2)}\n`);
    await f.record('plugin-build');
    f.writeSnapshot({ ...f.snapshot(), build });
    const entry = await f.record('plugin-metadata');
    expect(entry.formatVersion).toBe(1);
  });
});
