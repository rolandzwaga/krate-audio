// FR-086's "the node test globs name existing files": specs/krate-demo-phase4/spec.md FR-086; plan section 7, row
// "FR-004, FR-005, FR-006, FR-086" (moved here from package.test.ts by tasks.md correction 4). A renamed contract test
// cannot leave `npm run test:contracts` or the gate's suite running zero tests.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { describe, expect, it } from "vitest";

const PACKAGE_DIR = fileURLToPath(new URL("../..", import.meta.url));

/** Files directly in `dir` (relative to the package) whose names end in `suffix`. */
function filesEndingIn(dir: string, suffix: string): string[] {
  const full = path.join(PACKAGE_DIR, dir);
  if (!fs.existsSync(full)) return [];
  return fs
    .readdirSync(full, { withFileTypes: true })
    .filter((entry) => entry.isFile() && entry.name.endsWith(suffix))
    .map((entry) => entry.name);
}

/** The `<dir>/*<suffix>` globs quoted in a script; a glob of any other form is returned whole as an unparsed dir. */
function quotedGlobs(script: string): { readonly dir: string; readonly suffix: string }[] {
  const globs: { dir: string; suffix: string }[] = [];
  for (const match of script.matchAll(/"([^"]+)"/g)) {
    const glob = match[1] ?? "";
    const parts = /^(.+)\/\*([^/*]+)$/.exec(glob);
    globs.push(parts === null ? { dir: glob, suffix: "\0" } : { dir: parts[1] ?? "", suffix: parts[2] ?? "" });
  }
  return globs;
}

function testContractsScript(): string {
  const parsed: unknown = JSON.parse(fs.readFileSync(path.join(PACKAGE_DIR, "package.json"), "utf8"));
  if (typeof parsed !== "object" || parsed === null || !("scripts" in parsed)) throw new Error("package.json has no scripts");
  const scripts: unknown = parsed.scripts;
  if (typeof scripts !== "object" || scripts === null || !("test:contracts" in scripts)) {
    throw new Error("package.json has no test:contracts script");
  }
  const script: unknown = scripts["test:contracts"];
  if (typeof script !== "string") throw new Error("test:contracts is not a string");
  return script;
}

describe("FR-086 the node test globs match files", () => {
  it.each(["contracts/project", "contracts/presentation"])("%s holds at least one *.test.mjs", (dir) => {
    expect(filesEndingIn(dir, ".test.mjs").length).toBeGreaterThan(0);
  });

  it("every glob of test:contracts matches at least one file", () => {
    const globs = quotedGlobs(testContractsScript());
    expect(globs.length).toBeGreaterThan(0);
    for (const glob of globs) {
      expect(filesEndingIn(glob.dir, glob.suffix).length, `${glob.dir}/*${glob.suffix}`).toBeGreaterThan(0);
    }
  });

  it("the glob reader's own cases", () => {
    expect(quotedGlobs('node --test "contracts/project/*.test.mjs"')).toEqual([
      { dir: "contracts/project", suffix: ".test.mjs" },
    ]);
    expect(quotedGlobs('node --test "contracts/**"')).toEqual([{ dir: "contracts/**", suffix: "\0" }]);
  });
});
