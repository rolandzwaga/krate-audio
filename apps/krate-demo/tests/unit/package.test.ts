// The package configuration the exit codes cannot see: specs/krate-demo-phase4/spec.md FR-001 to FR-006, FR-008 and
// SC-023; plan section 7, rows "SC-023" and "FR-004, FR-005, FR-006" (the FR-086 case is contract-globs.test.ts).
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { isDeepStrictEqual } from "node:util";
import tseslint from "typescript-eslint";
import { describe, expect, it } from "vitest";

const PACKAGE_DIR = fileURLToPath(new URL("../..", import.meta.url));

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

function readJsonObject(relativePath: string): Record<string, unknown> {
  const parsed: unknown = JSON.parse(fs.readFileSync(path.join(PACKAGE_DIR, relativePath), "utf8"));
  if (!isRecord(parsed)) throw new Error(`${relativePath} is not a JSON object`);
  return parsed;
}

function stringMember(object: Record<string, unknown>, name: string): string {
  const value = object[name];
  if (typeof value !== "string") throw new Error(`member ${name} is not a string`);
  return value;
}

function recordMember(object: Record<string, unknown>, name: string): Record<string, unknown> {
  const value = object[name];
  if (!isRecord(value)) throw new Error(`member ${name} is not an object`);
  return value;
}

// ---- FR-004 -------------------------------------------------------------------------------------------------------

describe("FR-004 tsconfig", () => {
  const options = recordMember(readJsonObject("tsconfig.json"), "compilerOptions");

  it.each([
    "strict",
    "noUnusedLocals",
    "noUnusedParameters",
    "noFallthroughCasesInSwitch",
    "noUncheckedIndexedAccess",
    "exactOptionalPropertyTypes",
    "erasableSyntaxOnly",
    "verbatimModuleSyntax",
  ])("%s is true", (name) => {
    expect(options[name]).toBe(true);
  });

  it("lib has no DOM entry", () => {
    const lib = options.lib;
    expect(Array.isArray(lib)).toBe(true);
    const entries: readonly unknown[] = Array.isArray(lib) ? lib : [];
    for (const entry of entries) {
      expect(typeof entry).toBe("string");
      expect(String(entry).toLowerCase().startsWith("dom")).toBe(false);
    }
  });

  it("types includes node", () => {
    const types = options.types;
    expect(Array.isArray(types) && types.includes("node")).toBe(true);
  });
});

// ---- FR-005 -------------------------------------------------------------------------------------------------------

interface ConfigEntry {
  readonly rules?: Record<string, unknown>;
  readonly linterOptions?: Record<string, unknown>;
}

function toConfigEntries(value: unknown): readonly ConfigEntry[] {
  if (!Array.isArray(value)) throw new Error("the config is not an array");
  const entries: ConfigEntry[] = [];
  for (const item of value as readonly unknown[]) {
    if (!isRecord(item)) throw new Error("a config entry is not an object");
    const entry: { rules?: Record<string, unknown>; linterOptions?: Record<string, unknown> } = {};
    if (isRecord(item.rules)) entry.rules = item.rules;
    if (isRecord(item.linterOptions)) entry.linterOptions = item.linterOptions;
    entries.push(entry);
  }
  return entries;
}

async function loadEslintConfig(): Promise<readonly ConfigEntry[]> {
  // A URL string, not a literal specifier: a literal ".mjs" import has no type declaration.
  const href = pathToFileURL(path.join(PACKAGE_DIR, "eslint.config.mjs")).href;
  const loaded: unknown = await import(href);
  if (!isRecord(loaded)) throw new Error("eslint.config.mjs did not load as a module");
  return toConfigEntries(loaded.default);
}

describe("FR-005 eslint config", () => {
  it("reports unused disable directives as errors", async () => {
    const entries = await loadEslintConfig();
    expect(entries.some((e) => e.linterOptions?.reportUnusedDisableDirectives === "error")).toBe(true);
  });

  it("sets every rule of strictTypeChecked to the same value", async () => {
    const entries = await loadEslintConfig();
    const expected = toConfigEntries(tseslint.configs.strictTypeChecked);
    const missing: string[] = [];
    let ruleCount = 0;
    for (const strictEntry of expected) {
      for (const [name, value] of Object.entries(strictEntry.rules ?? {})) {
        ruleCount += 1;
        const found = entries.some((e) => e.rules !== undefined && isDeepStrictEqual(e.rules[name], value));
        if (!found) missing.push(name);
      }
    }
    expect(ruleCount).toBeGreaterThan(0);
    expect(missing).toEqual([]);
  });
});

// The scan for disable directives. The directive words in this file are built from fragments, so the scan of this
// file finds none.
const DIRECTIVE = "eslint-" + "disable";
const LINE_DIRECTIVE = new RegExp(String.raw`\/\/\s*` + DIRECTIVE + String.raw`(?:-next-line|-line)?(?=\s|$)(.*)$`, "gm");
const BLOCK_DIRECTIVE = new RegExp(
  String.raw`\/\*\s*` + DIRECTIVE + String.raw`(?:-next-line|-line)?(?=\s|\*\/)([\s\S]*?)\*\/`,
  "g",
);
const REASON = /-- \S/;

function directivesWithoutReason(text: string): string[] {
  const hits: string[] = [];
  for (const pattern of [LINE_DIRECTIVE, BLOCK_DIRECTIVE]) {
    for (const match of text.matchAll(pattern)) {
      if (!REASON.test(match[1] ?? "")) hits.push(match[0].trim());
    }
  }
  return hits;
}

const SCANNED_EXTENSIONS = new Set([".ts", ".mts", ".cts", ".js", ".mjs", ".cjs"]);

function listScannedFiles(dir: string): string[] {
  if (!fs.existsSync(dir)) return [];
  const files: string[] = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      if (entry.name !== "node_modules") files.push(...listScannedFiles(full));
    } else if (entry.isFile() && SCANNED_EXTENSIONS.has(path.extname(entry.name))) {
      files.push(full);
    }
  }
  return files;
}

describe("FR-005 every disable directive has a reason", () => {
  it("finds none without a reason in src, tests, contracts/project and the config files", () => {
    const files = [
      ...listScannedFiles(path.join(PACKAGE_DIR, "src")),
      ...listScannedFiles(path.join(PACKAGE_DIR, "tests")),
      ...listScannedFiles(path.join(PACKAGE_DIR, "contracts", "project")),
      ...["eslint.config.mjs", "vitest.config.ts", "tsconfig.json"].map((name) => path.join(PACKAGE_DIR, name)),
    ];
    const hits: string[] = [];
    for (const file of files) {
      for (const hit of directivesWithoutReason(fs.readFileSync(file, "utf8"))) {
        hits.push(`${path.relative(PACKAGE_DIR, file)}: ${hit}`);
      }
    }
    expect(hits).toEqual([]);
  });

  it("the scan's own cases", () => {
    expect(directivesWithoutReason("// " + DIRECTIVE + "-next-line no-console\nx();")).toHaveLength(1);
    expect(directivesWithoutReason("x(); // " + DIRECTIVE + "-line")).toHaveLength(1);
    expect(directivesWithoutReason("/* " + DIRECTIVE + " no-console */")).toHaveLength(1);
    expect(directivesWithoutReason("// " + DIRECTIVE + "-next-line no-console -- the CLI prints")).toEqual([]);
    expect(directivesWithoutReason("/* " + DIRECTIVE + " no-console -- the CLI prints */")).toEqual([]);
    expect(directivesWithoutReason("const s = '" + DIRECTIVE + "';")).toEqual([]);
  });
});

// ---- FR-006 -------------------------------------------------------------------------------------------------------

describe("FR-006 the krate-demo script", () => {
  it("runs one .ts entry module with node, and the module exists", () => {
    const script = stringMember(recordMember(readJsonObject("package.json"), "scripts"), "krate-demo");
    const match = /^node (\S+\.ts)$/.exec(script);
    expect(match).not.toBeNull();
    const entry = match?.[1] ?? "";
    expect(fs.statSync(path.join(PACKAGE_DIR, entry), { throwIfNoEntry: false })?.isFile()).toBe(true);
  });
});

// ---- SC-023 -------------------------------------------------------------------------------------------------------

const PIN_RULES: readonly RegExp[] = [/^\d+\.\d+\.\d+$/, /^npm:(?:@[^/@]+\/)?[^@]+@\d+\.\d+\.\d+$/];

function isExactPin(version: string): boolean {
  return PIN_RULES.some((rule) => rule.test(version));
}

/** The floor of a caret range "^24.x.y" as [major, minor, patch]; undefined for any other form. */
function caretFloor(range: string): readonly [number, number, number] | undefined {
  const match = /^\^(\d+)\.(\d+)\.(\d+)$/.exec(range);
  if (match === null) return undefined;
  return [Number(match[1]), Number(match[2]), Number(match[3])];
}

describe("SC-023 package pins", () => {
  const pkg = readJsonObject("package.json");

  it("pins", () => {
    const unpinned: string[] = [];
    let count = 0;
    for (const group of ["dependencies", "devDependencies"]) {
      for (const [name, version] of Object.entries(recordMember(pkg, group))) {
        count += 1;
        if (typeof version !== "string" || !isExactPin(version)) unpinned.push(`${group}.${name}`);
      }
    }
    expect(count).toBeGreaterThan(0);
    expect(unpinned).toEqual([]);

    // A caret range on major 24 is below 25 by definition; its floor must be the type-stripping release 24.12.0.
    const floor = caretFloor(stringMember(recordMember(pkg, "engines"), "node"));
    expect(floor).toBeDefined();
    const [major, minor] = floor ?? [0, 0, 0];
    expect(major).toBe(24);
    expect(minor).toBeGreaterThanOrEqual(12);

    expect(pkg.private).toBe(true);
    expect(pkg.type).toBe("module");
  });

  it("the pin rule's own cases", () => {
    for (const good of ["6.0.3", "npm:@typescript/typescript6@6.0.2", "npm:typescript@7.0.2"]) {
      expect(isExactPin(good), good).toBe(true);
    }
    for (const bad of ["npm:typescript@^7.0.2", "^8.20.0", "~1.2.3", "latest"]) {
      expect(isExactPin(bad), bad).toBe(false);
    }
    expect(caretFloor("^24.12.0")).toEqual([24, 12, 0]);
    expect(caretFloor(">=24.12.0")).toBeUndefined();
  });
});

// ---- SC-018 -------------------------------------------------------------------------------------------------------

// specs/krate-demo-phase7/spec.md SC-018 (package half) and FR-074: phase 7 adds no dependency. A guard: the lists are
// the ones package.json held before phase 7.
describe("SC-018 package dependencies", () => {
  it("SC-018 phase 7 adds no dependency", () => {
    const pkg = readJsonObject("package.json");
    expect(recordMember(pkg, "dependencies")).toEqual({ ajv: "8.20.0" });
    expect(recordMember(pkg, "devDependencies")).toEqual({
      "@eslint/js": "10.0.1",
      "@types/node": "24.19.5",
      eslint: "10.17.0",
      typescript: "6.0.3",
      "typescript-eslint": "8.76.0",
      vite: "8.4.4",
      vitest: "5.1.2",
    });
  });
});
