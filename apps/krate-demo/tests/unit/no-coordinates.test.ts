// No contract can hold a coordinate: specs/krate-demo-phase12/spec.md FR-061 and SC-022 (schema part); tasks.md T063;
// specs/Krate-demo-roadmap.md Phase 12 "No coordinate route exists" (R13). The walk covers the demo-file, catalog,
// snapshot, host-protocol and presentation schemas and everything they reference.

import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

const CONTRACTS = new URL('../../contracts/', import.meta.url);
const SUFFIX = '.schema.json';

/** The names no field may have: specs/krate-demo/contracts/presentation-api.md, "Nothing internal is exposed" (FR-052). */
const COORDINATE_NAMES: ReadonlySet<string> = new Set([
  'x', 'y', 'width', 'height', 'left', 'top', 'right', 'bottom', 'rect', 'bounds', 'origin', 'size', 'position', 'point',
  'coordinates', 'pixels', 'handle',
]);

/**
 * The 14 JSON Pointers FR-061 allows: the editor window's size in its messages and log lines, and the `origin` of
 * `plugin.edit`, which says who made the edit. A new hit is a decision for the user, never just a new line here.
 */
const EXCEPTIONS: readonly string[] = [
  'host-protocol/common.schema.json#/$defs/editorSize/properties/height',
  'host-protocol/common.schema.json#/$defs/editorSize/properties/width',
  'host-protocol/host-log.schema.json#/$defs/editorOpen/properties/fields/properties/height',
  'host-protocol/host-log.schema.json#/$defs/editorOpen/properties/fields/properties/width',
  'host-protocol/host-log.schema.json#/$defs/resizeView/properties/fields/properties/height',
  'host-protocol/host-log.schema.json#/$defs/resizeView/properties/fields/properties/width',
  'host-protocol/plugin-edit.schema.json#/$defs/beginOrEnd/properties/origin',
  'host-protocol/plugin-edit.schema.json#/$defs/perform/properties/origin',
  'host-protocol/window-info.schema.json#/$defs/response/properties/result/properties/height',
  'host-protocol/window-info.schema.json#/$defs/response/properties/result/properties/width',
  'host-protocol/window-setSize.schema.json#/$defs/request/properties/params/properties/height',
  'host-protocol/window-setSize.schema.json#/$defs/request/properties/params/properties/width',
  'host-protocol/window-setSize.schema.json#/$defs/response/properties/result/properties/height',
  'host-protocol/window-setSize.schema.json#/$defs/response/properties/result/properties/width',
];

/** Keywords whose value maps free names to schemas; only the first two name properties of the instance. */
const PROPERTY_MAPS: ReadonlySet<string> = new Set(['properties', 'patternProperties']);
const NAME_MAPS: ReadonlySet<string> = new Set([...PROPERTY_MAPS, '$defs', 'dependentSchemas']);
/** Keywords whose value is instance data, not a schema. */
const DATA_KEYWORDS: ReadonlySet<string> = new Set(['enum', 'const', 'default', 'examples', 'required']);

type JsonObject = Readonly<Record<string, unknown>>;
/** A schema and the name its pointers are printed with (a path under contracts/). */
interface SchemaFile { readonly file: string; readonly schema: JsonObject }
type SchemaIndex = ReadonlyMap<string, SchemaFile>;

function isObject(value: unknown): value is JsonObject {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

const escapeToken = (token: string): string => token.replaceAll('~', '~0').replaceAll('/', '~1');
const unescapeToken = (token: string): string => token.replaceAll('~1', '/').replaceAll('~0', '~');

function valueAt(root: JsonObject, pointer: string): unknown {
  let node: unknown = root;
  for (const token of pointer.split('/').slice(1).map(unescapeToken)) {
    if (Array.isArray(node)) node = node[Number(token)];
    else node = isObject(node) && Object.hasOwn(node, token) ? node[token] : undefined;
  }
  return node;
}

/** The sorted `<file>#<pointer>` of every property with a coordinate name, in the roots and all they reference. */
function coordinateProperties(roots: readonly SchemaFile[], index: SchemaIndex): string[] {
  const visited = new Set<string>();
  const hits: string[] = [];

  const follow = (from: SchemaFile, ref: string): void => {
    const hash = ref.indexOf('#');
    const id = hash === -1 ? ref : ref.slice(0, hash);
    const pointer = hash === -1 ? '' : ref.slice(hash + 1);
    const target = id === '' ? from : index.get(id);
    const node = target === undefined ? undefined : valueAt(target.schema, pointer);
    if (target === undefined || node === undefined) throw new Error(`${from.file}: "${ref}" resolves to nothing`);
    walk(target, node, pointer);
  };

  const walk = (owner: SchemaFile, node: unknown, pointer: string): void => {
    if (Array.isArray(node)) {
      node.forEach((item, i) => { walk(owner, item, `${pointer}/${String(i)}`); });
      return;
    }
    if (!isObject(node)) return;
    const location = `${owner.file}#${pointer}`;
    if (visited.has(location)) return;
    visited.add(location);
    for (const [keyword, value] of Object.entries(node)) {
      if (DATA_KEYWORDS.has(keyword)) continue;
      if (keyword === '$ref' && typeof value === 'string') {
        follow(owner, value);
      } else if (NAME_MAPS.has(keyword) && isObject(value)) {
        for (const [name, child] of Object.entries(value)) {
          const childPointer = `${pointer}/${keyword}/${escapeToken(name)}`;
          if (PROPERTY_MAPS.has(keyword) && COORDINATE_NAMES.has(name)) hits.push(`${owner.file}#${childPointer}`);
          walk(owner, child, childPointer);
        }
      } else {
        walk(owner, value, `${pointer}/${keyword}`);
      }
    }
  };

  for (const root of roots) walk(root, root.schema, '');
  return hits.sort();
}

function indexOf(files: readonly SchemaFile[]): SchemaIndex {
  return new Map(files.map((f) => {
    if (typeof f.schema.$id !== 'string') throw new Error(`${f.file} has no $id`);
    return [f.schema.$id, f];
  }));
}

function contractSchemas(): SchemaFile[] {
  const files: SchemaFile[] = [];
  for (const dir of fs.readdirSync(CONTRACTS, { withFileTypes: true })) {
    if (!dir.isDirectory() || dir.name === 'node_modules') continue;
    for (const name of fs.readdirSync(new URL(`${dir.name}/`, CONTRACTS))) {
      if (!name.endsWith(SUFFIX)) continue;
      const file = `${dir.name}/${name}`;
      const schema: unknown = JSON.parse(fs.readFileSync(new URL(file, CONTRACTS), 'utf8'));
      if (!isObject(schema)) throw new Error(`contracts/${file} is not an object`);
      files.push({ file, schema });
    }
  }
  return files;
}

/** The five families of FR-061: three single files and two whole directories. */
const ROOT_FILES = [
  'demo-file/demo-file.schema.json', 'catalog/catalog.schema.json', 'plugin-metadata/plugin-metadata.schema.json',
] as const;
const ROOT_DIRECTORIES = ['host-protocol/', 'presentation/'] as const;

describe('FR-061 no contract holds a coordinate', () => {
  const all = contractSchemas();
  const roots = all.filter(({ file }) =>
    ROOT_FILES.some((f) => f === file) || ROOT_DIRECTORIES.some((d) => file.startsWith(d)));

  it('the walk starts from all five schema families', () => {
    const files = roots.map((r) => r.file);
    expect(files).toEqual(expect.arrayContaining([...ROOT_FILES]));
    for (const dir of ROOT_DIRECTORIES) expect(files.filter((f) => f.startsWith(dir)).length, dir).toBeGreaterThan(1);
  });

  it('the only properties with a coordinate name are the listed exceptions, and each of those still exists', () => {
    expect(coordinateProperties(roots, indexOf(all))).toEqual([...EXCEPTIONS].sort());
  });
});

describe('the schema walk', () => {
  const hitsOf = (schema: JsonObject, ...others: readonly SchemaFile[]): string[] => {
    const root: SchemaFile = { file: 'root', schema: { $id: 'urn:test:root', ...schema } };
    return coordinateProperties([root], indexOf([root, ...others]));
  };
  const planted = { type: 'object', properties: { x: { type: 'number' } } };

  it.each<[string, JsonObject, string]>([
    ['at the root', planted, 'root#/properties/x'],
    ['in a $defs nothing references', { $defs: { spot: planted } }, 'root#/$defs/spot/properties/x'],
    ['in a oneOf branch', { oneOf: [{ type: 'null' }, planted] }, 'root#/oneOf/1/properties/x'],
    ['in items', { type: 'array', items: planted }, 'root#/items/properties/x'],
  ])('finds a property planted %s', (_where, schema, pointer) => {
    expect(hitsOf(schema)).toEqual([pointer]);
  });

  it.each([...COORDINATE_NAMES])('finds a property named %s', (name) => {
    expect(hitsOf({ properties: { [name]: true } })).toEqual([`root#/properties/${name}`]);
  });

  it('follows a reference into another schema, reports its hit once and ends on a cycle', () => {
    const other: SchemaFile = {
      file: 'other',
      schema: {
        $id: 'urn:test:other',
        $defs: { 'a/b': { properties: { rect: true, next: { $ref: '#/$defs/a~1b' }, back: { $ref: 'urn:test:root' } } } },
      },
    };
    const ref = { $ref: 'urn:test:other#/$defs/a~1b' };
    expect(hitsOf({ properties: { first: ref, second: ref } }, other)).toEqual(['other#/$defs/a~1b/properties/rect']);
  });

  it('reports a reference that resolves to nothing', () => {
    expect(() => hitsOf({ $ref: 'urn:test:absent' })).toThrow('resolves to nothing');
    expect(() => hitsOf({ $ref: '#/$defs/absent' })).toThrow('resolves to nothing');
  });

  it('does not take a definition name, a value or a property called "properties" for a coordinate', () => {
    expect(hitsOf({
      $defs: { size: { enum: ['x', 'width'] } },
      properties: { properties: { const: { properties: { x: 1 } } }, axis: { $ref: '#/$defs/size' } },
    })).toEqual([]);
  });
});
