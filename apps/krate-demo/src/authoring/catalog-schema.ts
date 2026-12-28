// The catalog's schema check (specs/krate-demo-phase8/plan.md section 3.3 and PD5; FR-013): one Ajv2020, strict, built
// on first use (the idiom of src/metadata/schemas.ts:14-53), over the schemas catalog.schema.json references, then the
// catalog schema itself. The validator compiles `{ $ref: CATALOG_SCHEMA_ID }`; refs resolve against `$id`, never the file
// location (https://ajv.js.org/guide/combining-schemas.html).

import * as fs from 'node:fs';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject, ValidateFunction } from 'ajv/dist/2020.js';

import type { SchemaIssue } from '../metadata/schemas.ts';

export const CATALOG_SCHEMA_ID = 'urn:krate-demo:catalog:v1';

/** Added in this order: the authoring view refs the pattern schema, the catalog the view and the validation report. */
const SCHEMA_FILES = [
  'presentation/common.schema.json',
  'midi-pattern/midi-pattern.schema.json',
  'plugin-metadata/authoring-view.schema.json',
  'validation-report/validation-report.schema.json',
  'catalog/catalog.schema.json',
] as const;

let validate: ValidateFunction | undefined;

function readSchema(file: string): AnySchemaObject {
  const schema: unknown = JSON.parse(fs.readFileSync(new URL(`../../contracts/${file}`, import.meta.url), 'utf8'));
  if (typeof schema !== 'object' || schema === null) throw new Error(`contracts/${file} is not an object`);
  return schema;
}

function validator(): ValidateFunction {
  if (validate === undefined) {
    const ajv = new Ajv2020({ strict: true, allErrors: true });
    for (const file of SCHEMA_FILES) ajv.addSchema(readSchema(file));
    validate = ajv.compile({ $ref: CATALOG_SCHEMA_ID });
  }
  return validate;
}

/** The catalog schema's issues for `value`; `[]` when it is a valid catalog (any other `schemaVersion` is refused). */
export function validateCatalogShape(value: unknown): readonly SchemaIssue[] {
  const check = validator();
  if (check(value)) return [];
  return (check.errors ?? []).map((e) => ({ keyword: e.keyword, instancePath: e.instancePath, message: e.message ?? '' }));
}
