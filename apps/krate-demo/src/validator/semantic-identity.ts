// Plugin identity and version (spec DS14; plan section 3.10): plugin_mismatch, plugin_version_incompatible, plugin_version_differs.
// One of the seven semantic rule families behind semantic.ts (specs/krate-demo-phase7/tasks.md correction 1).

import { finding } from './findings.ts';
import type { Finding } from './findings.ts';
import { pointer } from './pointer.ts';
import type { FamilyInput } from './semantic-input.ts';

/** A dotted version's components as integers (the schema admits 1 to 4 groups of 1 to 9 digits). */
function componentsOf(version: string): readonly number[] {
  return version.split('.').map((c) => Number.parseInt(c, 10));
}

/** Compares two dotted versions component by component, missing components 0: negative, 0 or positive. */
export function compareVersions(a: string, b: string): number {
  const left = componentsOf(a);
  const right = componentsOf(b);
  for (let i = 0; i < Math.max(left.length, right.length); i++) {
    const d = (left[i] ?? 0) - (right[i] ?? 0);
    if (d !== 0) return d;
  }
  return 0;
}

/**
 * DS14: `pluginId` must be the catalog's plugin ID; `pluginVersion` against the plugin build's version as dotted
 * integers (missing components 0): another first component or a newer file version is refused, any other difference
 * is a warning. A member with a schema finding is not checked.
 */
export function identityFindings(input: FamilyInput): readonly Finding[] {
  const findings: Finding[] = [];
  const catalogId = input.context.snapshot.plugin.id;
  const idPath = pointer('pluginId');
  const pluginId: unknown = input.doc.pluginId;
  if (input.valid(idPath) && typeof pluginId === 'string' && pluginId !== catalogId) {
    findings.push(finding('plugin_mismatch', idPath, {
      value: pluginId,
      allowed: { values: [catalogId] },
      message: `\`pluginId\` is "${pluginId}", but the catalog is for the plugin "${catalogId}".`,
      fixHint: `Set \`pluginId\` to "${catalogId}".`,
    }));
  }

  const build = input.context.pluginBuild.pluginVersion;
  const versionPath = pointer('pluginVersion');
  const fileVersion: unknown = input.doc.pluginVersion;
  if (!input.valid(versionPath) || typeof fileVersion !== 'string') return findings;
  const file = componentsOf(fileVersion);
  const built = componentsOf(build);
  const order = compareVersions(fileVersion, build);
  if (order === 0) return findings;
  const parts = { value: fileVersion, allowed: { values: [build] }, fixHint: `Set \`pluginVersion\` to "${build}" and check the actions against that build's catalog.` };
  if ((file[0] ?? 0) !== (built[0] ?? 0) || order > 0) {
    const why = (file[0] ?? 0) !== (built[0] ?? 0) ? 'another first component than' : 'newer than';
    findings.push(finding('plugin_version_incompatible', versionPath, {
      ...parts,
      message: `\`pluginVersion\` ${fileVersion} is ${why} the plugin build's version ${build}.`,
    }));
  } else {
    findings.push(finding('plugin_version_differs', versionPath, {
      ...parts,
      message: `\`pluginVersion\` ${fileVersion} is older than the plugin build's version ${build}; the file is replayed on ${build}.`,
    }));
  }
  return findings;
}
