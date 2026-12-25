// The catalog's schema checks (specs/krate-demo-phase6/plan.md section 3.2): one Ajv2020, strict, built on first use
// (the idiom of src/project/schema.ts), over the presentation schemas the snapshot refs, the MIDI pattern, the authoring
// view, the snapshot and the sidecar. Each validator compiles `{ $ref: <$id> }`; refs resolve against `$id`, never the file
// location (https://ajv.js.org/guide/combining-schemas.html).

import * as fs from 'node:fs';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject, ValidateFunction } from 'ajv/dist/2020.js';

/** One schema issue (the project's `SchemaIssue` shape, repeated so `src/project` is not imported). */
export interface SchemaIssue { readonly keyword: string; readonly instancePath: string; readonly message: string }

/**
 * Added in this order: the authoring view refs the pattern schema's `$defs/event`, the snapshot and sidecar the view, and
 * the snapshot's `presentation` the two presentation answers (specs/krate-demo-phase12/plan.md section 4.3).
 */
const SCHEMA_FILES = [
  'presentation/common.schema.json',
  'presentation/element.schema.json',
  'presentation/get-presentation-capabilities.schema.json',
  'presentation/get-presentation-schema.schema.json',
  'midi-pattern/midi-pattern.schema.json',
  'plugin-metadata/authoring-view.schema.json',
  'plugin-metadata/plugin-metadata.schema.json',
  'plugin-metadata/sidecar.schema.json',
] as const;

const SNAPSHOT_ID = 'urn:krate-demo:plugin-metadata:v1';
const AUTHORING_VIEW_ID = 'urn:krate-demo:plugin-metadata:v1:authoring-view';
const SIDECAR_ID = 'urn:krate-demo:plugin-sidecar:v1';
const PATTERN_ID = 'urn:krate-demo:midi-pattern:v1';

let ajv: Ajv2020 | undefined;
const compiled = new Map<string, ValidateFunction>();

function readSchema(file: string): AnySchemaObject {
  const schema: unknown = JSON.parse(fs.readFileSync(new URL(`../../contracts/${file}`, import.meta.url), 'utf8'));
  if (typeof schema !== 'object' || schema === null) throw new Error(`contracts/${file} is not an object`);
  return schema;
}

function instance(): Ajv2020 {
  if (ajv === undefined) {
    const created = new Ajv2020({ strict: true, allErrors: true });
    for (const file of SCHEMA_FILES) created.addSchema(readSchema(file));
    ajv = created;
  }
  return ajv;
}

function issuesOf(id: string, value: unknown): readonly SchemaIssue[] {
  let validate = compiled.get(id);
  if (validate === undefined) {
    validate = instance().compile({ $ref: id });
    compiled.set(id, validate);
  }
  if (validate(value)) return [];
  return (validate.errors ?? []).map((e) => ({ keyword: e.keyword, instancePath: e.instancePath, message: e.message ?? '' }));
}

export function validateSnapshotShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf(SNAPSHOT_ID, value);
}

export function validateAuthoringViewShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf(AUTHORING_VIEW_ID, value);
}

export function validateSidecarShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf(SIDECAR_ID, value);
}

export function validatePatternShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf(PATTERN_ID, value);
}
