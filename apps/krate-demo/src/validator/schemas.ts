// The validator's schema checks (specs/krate-demo-phase7/plan.md section 3.5): the Ajv idiom of
// src/metadata/schemas.ts:14-53 with its own instance, `new Ajv2020({ strict: true, allErrors: true, discriminator: true,
// verbose: true })` (PD2, PD3), over the presentation common, element, get-presentation-schema and
// get-presentation-capabilities schemas, the demo file and the validation report. Built on first use; a schema that fails to compile throws there (R1).

import * as fs from 'node:fs';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject, ErrorObject, ValidateFunction } from 'ajv/dist/2020.js';

import type { SchemaIssue } from '../metadata/schemas.ts';

export type { SchemaIssue } from '../metadata/schemas.ts';

/** Added in this order: the demo file and the presentation responses ref the common and element schemas. */
const SCHEMA_FILES = [
  'presentation/common.schema.json',
  'presentation/element.schema.json',
  'presentation/get-presentation-schema.schema.json',
  'presentation/get-presentation-capabilities.schema.json',
  'demo-file/demo-file.schema.json',
  'validation-report/validation-report.schema.json',
] as const;

const DEMO_FILE_ID = 'urn:krate-demo:demo-file:v1';
const REPORT_ID = 'urn:krate-demo:validation-report:v1';
const PRESENTATION_RESPONSE_REF = 'urn:krate-demo:presentation:v1:get-presentation-schema#/$defs/response';
const CAPABILITIES_RESPONSE_REF = 'urn:krate-demo:presentation:v1:get-presentation-capabilities#/$defs/response';

let ajv: Ajv2020 | undefined;
const compiled = new Map<string, ValidateFunction>();
let discriminators: ReadonlyMap<string, readonly string[]> | undefined;

function readSchema(file: string): AnySchemaObject {
  const schema: unknown = JSON.parse(fs.readFileSync(new URL(`../../contracts/${file}`, import.meta.url), 'utf8'));
  if (typeof schema !== 'object' || schema === null) throw new Error(`contracts/${file} is not an object`);
  return schema;
}

function instance(): Ajv2020 {
  if (ajv === undefined) {
    const created = new Ajv2020({ strict: true, allErrors: true, discriminator: true, verbose: true });
    for (const file of SCHEMA_FILES) created.addSchema(readSchema(file));
    ajv = created;
  }
  return ajv;
}

function validatorOf(ref: string): ValidateFunction {
  let validate = compiled.get(ref);
  if (validate === undefined) {
    validate = instance().compile({ $ref: ref });
    compiled.set(ref, validate);
  }
  return validate;
}

/** A copy of the errors: Ajv replaces `validate.errors` on the next call. */
function errorsOf(ref: string, value: unknown): readonly ErrorObject[] {
  const validate = validatorOf(ref);
  if (validate(value)) return [];
  return [...(validate.errors ?? [])];
}

function issuesOf(ref: string, value: unknown): readonly SchemaIssue[] {
  return errorsOf(ref, value).map((e) => ({ keyword: e.keyword, instancePath: e.instancePath, message: e.message ?? '' }));
}

/** The raw Ajv errors of the demo-file schema, for schema-findings.ts. */
export function demoFileErrors(value: unknown): readonly ErrorObject[] {
  return errorsOf(DEMO_FILE_ID, value);
}

/** record.ts (FR-062) and the tests. */
export function validateReportShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf(REPORT_ID, value);
}

/** PD19 and the fixtures (SC-001): `get-presentation-schema.schema.json#/$defs/response`. */
export function validatePresentationSchemaShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf(PRESENTATION_RESPONSE_REF, value);
}

/** `get-presentation-capabilities.schema.json#/$defs/response` (specs/krate-demo-phase12/plan.md section 3.8). */
export function validatePresentationCapabilitiesShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf(CAPABILITIES_RESPONSE_REF, value);
}

function objectOf(value: unknown, what: string): Record<string, unknown> {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error(`${what} is not an object`);
  return value as Record<string, unknown>;
}

/** A branch's tag values: its `properties[tag]` `const` or `enum` (PD2's layout). */
function tagValuesOf(branch: Record<string, unknown>, tag: string, what: string): string[] {
  const property = objectOf(objectOf(branch.properties, `${what} properties`)[tag], `${what} properties.${tag}`);
  const values: unknown[] = property.const !== undefined ? [property.const] : Array.isArray(property.enum) ? property.enum : [];
  if (values.length === 0 || !values.every((v): v is string => typeof v === 'string')) {
    throw new Error(`${what}: properties.${tag} has no string const or enum`);
  }
  return values;
}

/**
 * Each discriminator of the demo-file schema, keyed by the JSON Pointer of its `discriminator` keyword in that schema
 * (`#/$defs/action/discriminator`, `#/$defs/midi/discriminator`, `#/$defs/presentation/discriminator`), to the tag
 * values of its `oneOf` branches in branch order. Ajv's own `schemaPath` on a discriminator error is `#/discriminator`
 * for all three (it is relative to the inlined `$defs` entry), so schema-findings.ts tells them apart by the error's
 * `parentSchema`. Read once from the schema Ajv compiled.
 */
export function discriminatorValues(): ReadonlyMap<string, readonly string[]> {
  if (discriminators === undefined) {
    const root = objectOf(instance().getSchema(DEMO_FILE_ID)?.schema, DEMO_FILE_ID);
    const defs = objectOf(root.$defs, `${DEMO_FILE_ID} $defs`);
    const map = new Map<string, readonly string[]>();
    for (const [name, def] of Object.entries(defs)) {
      const schema = objectOf(def, `$defs/${name}`);
      if (schema.discriminator === undefined) continue;
      const tag = objectOf(schema.discriminator, `$defs/${name} discriminator`).propertyName;
      if (typeof tag !== 'string' || !Array.isArray(schema.oneOf)) throw new Error(`$defs/${name}: malformed discriminator`);
      const values = schema.oneOf.flatMap((entry: unknown, i: number) => {
        const ref = objectOf(entry, `$defs/${name} oneOf/${String(i)}`).$ref;
        if (typeof ref !== 'string' || !ref.startsWith('#/$defs/')) throw new Error(`$defs/${name} oneOf/${String(i)}: not a local $ref`);
        const target = ref.slice('#/$defs/'.length);
        return tagValuesOf(objectOf(defs[target], ref), tag, ref);
      });
      map.set(`#/$defs/${name}/discriminator`, values);
    }
    discriminators = map;
  }
  return discriminators;
}
