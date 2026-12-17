// The project contracts' shape checks (plan §3.2.5; FR-027, FR-033, FR-039).
// Each schema is read and compiled lazily on first use, with one Ajv2020 instance (plan PD2).

import * as fs from 'node:fs';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject, ValidateFunction } from 'ajv/dist/2020.js';

export interface SchemaIssue {
  readonly keyword: string;
  readonly instancePath: string;
  readonly message: string;
}

let ajv: Ajv2020 | undefined;
const compiled = new Map<string, ValidateFunction>();

function validatorFor(name: string): ValidateFunction {
  let validate = compiled.get(name);
  if (validate === undefined) {
    ajv ??= new Ajv2020({ strict: true, allErrors: true });
    const schema: unknown = JSON.parse(
      fs.readFileSync(new URL(`../../contracts/project/${name}`, import.meta.url), 'utf8'),
    );
    if (typeof schema !== 'object' || schema === null) throw new Error(`contracts/project/${name} is not an object`);
    validate = ajv.compile(schema as AnySchemaObject);
    compiled.set(name, validate);
  }
  return validate;
}

function issuesOf(name: string, value: unknown): readonly SchemaIssue[] {
  const validate = validatorFor(name);
  if (validate(value)) return [];
  return (validate.errors ?? []).map((e) => ({
    keyword: e.keyword,
    instancePath: e.instancePath,
    message: e.message ?? '',
  }));
}

export function validateManifestShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf('project.schema.json', value);
}

export function validatePluginBuildShape(value: unknown): readonly SchemaIssue[] {
  return issuesOf('plugin-build.schema.json', value);
}
