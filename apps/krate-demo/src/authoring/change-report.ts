// The pack's changes.json (specs/krate-demo-phase22/plan.md sections 3.6 and 4.3, PD12; spec FR-030, FR-031): the change
// list between an old snapshot and the project's, as `diffSnapshots` gives it, with both versions and both files'
// SHA-256. It names no file. Built and checked in memory; writes nothing.

import * as fs from 'node:fs';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject } from 'ajv/dist/2020.js';

import { diffSnapshots, readOldSnapshot } from '../metadata/diff.ts';
import type { ChangeLine } from '../metadata/diff.ts';
import type { Snapshot } from '../metadata/types.ts';
import { sha256Hex } from '../project/hash.ts';
import { PackError } from './errors.ts';

interface ChangeReportSide { readonly pluginVersion: string; readonly snapshotSha256: string }

export interface ChangeReport {
  readonly schemaVersion: 1;
  readonly pluginId: string;
  readonly from: ChangeReportSide;
  readonly to: ChangeReportSide;
  readonly changes: readonly ChangeLine[];
}

function readSchema(file: string): AnySchemaObject {
  const schema: unknown = JSON.parse(fs.readFileSync(new URL(`../../contracts/${file}`, import.meta.url), 'utf8'));
  if (typeof schema !== 'object' || schema === null) throw new Error(`contracts/${file} is not an object`);
  return schema;
}

/** A report that its schema refuses is a defect of this module: both snapshots were read through their own schema. */
function requireValid(report: ChangeReport): void {
  const ajv = new Ajv2020({ strict: true, allErrors: true });
  ajv.addSchema(readSchema('presentation/common.schema.json'));
  const validate = ajv.compile(readSchema('catalog/change-report.schema.json'));
  if (validate(report)) return;
  const issues = (validate.errors ?? []).map((e) => `${e.instancePath === '' ? '/' : e.instancePath}: ${e.message ?? ''}`);
  throw new Error(`changes.json fails change-report.schema.json: ${issues.join('; ')}`);
}

/**
 * The bytes of changes.json for the old snapshot in `bytes`; `file` is only named in a refusal. `E_CHANGES_FROM` when it
 * is no snapshot that this build reads, or one of another plugin than `snapshot`.
 */
export function changeReportBytes(input: {
  readonly file: string; readonly bytes: Uint8Array; readonly snapshot: Snapshot; readonly snapshotSha256: string;
}): Uint8Array {
  const { file, snapshot } = input;
  const old = readOldSnapshot(input.bytes);
  if (!old.ok) throw new PackError('E_CHANGES_FROM', `${file}: ${old.reason}`, file);
  const from = old.snapshot.plugin;
  const to = snapshot.plugin;
  if (from.id !== to.id) {
    throw new PackError('E_CHANGES_FROM', `${file}: a snapshot of the plugin ${from.id}, not of ${to.id}`, file);
  }
  const report: ChangeReport = {
    schemaVersion: 1,
    pluginId: to.id,
    from: { pluginVersion: from.version, snapshotSha256: sha256Hex(input.bytes) },
    to: { pluginVersion: to.version, snapshotSha256: input.snapshotSha256 },
    changes: diffSnapshots(old, snapshot),
  };
  requireValid(report);
  return new TextEncoder().encode(`${JSON.stringify(report, null, 2)}\n`);
}
