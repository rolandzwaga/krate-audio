// Source scans: specs/krate-demo-phase4/spec.md FR-007, FR-011 (SC-013 names), FR-063 (SC-024) and the local cover of
// SC-014 "none skipped"; plan section 7 rows "SC-013", "SC-024" and "SC-014 none skipped"; tasks.md T005.
// Every forbidden text this file's own cases need is built from fragments, so the scans of this file find nothing.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { stripComments } from '../helpers/strip-comments.ts';

const PACKAGE_DIR = fileURLToPath(new URL('../..', import.meta.url));
const SRC_DIR = path.join(PACKAGE_DIR, 'src');

function listFiles(dir: string, accept: (name: string) => boolean): string[] {
  if (!fs.existsSync(dir)) return [];
  const files: string[] = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      if (entry.name !== 'node_modules') files.push(...listFiles(full, accept));
    } else if (entry.isFile() && accept(entry.name)) {
      files.push(full);
    }
  }
  return files;
}

function listDirectories(dir: string): string[] {
  const dirs: string[] = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    if (!entry.isDirectory() || entry.name === 'node_modules') continue;
    const full = path.join(dir, entry.name);
    dirs.push(full, ...listDirectories(full));
  }
  return dirs;
}

function relative(file: string): string {
  return path.relative(PACKAGE_DIR, file).split(path.sep).join('/');
}

const srcTsFiles = (): string[] => listFiles(SRC_DIR, (name) => name.endsWith('.ts'));

describe('the comment stripper', () => {
  it('removes line and block comments and keeps strings, templates and regular expressions', () => {
    const slash2 = '/' + '/';
    expect(stripComments('a(); ' + slash2 + ' gone\nb();')).toBe('a();  \nb();');
    expect(stripComments('a(/' + '* gone *' + '/);')).toBe('a( );');
    expect(stripComments('/' + '* one\ntwo *' + '/x')).toBe(' \nx');
    expect(stripComments("const u = 'https:" + slash2 + "x';")).toBe("const u = 'https:" + slash2 + "x';");
    expect(stripComments('const t = `a' + slash2 + 'b`;')).toBe('const t = `a' + slash2 + 'b`;');
    const regexLiteral = "const r = /['\"]\\/\\//; x();"; // a regular expression holding a quote and an escaped `//`
    expect(stripComments(regexLiteral)).toBe(regexLiteral);
    expect(stripComments('const q = a / b; ' + slash2 + ' c')).toBe('const q = a / b;  ');
  });
});

// ---- SC-013 names (FR-007, FR-011) ----------------------------------------------------------------------------------

const FORBIDDEN_TOKENS = ['ingest', 'planner', 'prompt', 'llm', 'tts', 'speech', 'approval', 'approve', 'mcp'] as const;
const FORBIDDEN_DIRECTORIES = ['ingest', 'planner', 'prompts', 'mcp', 'tts', 'speech'] as const;
const FR007_DIRECTORIES = [
  'assembly',
  'authoring',
  'capture',
  'cli',
  'engine',
  'host',
  'metadata',
  'narration',
  'presentation',
  'project',
  'validator',
] as const;

/** Splits a name into words at camelCase / PascalCase boundaries and at `_`, `-`, `.` (FR-011). */
function wordsOf(name: string): string[] {
  return name
    .replace(/([a-z0-9])([A-Z])/g, '$1 $2')
    .replace(/([A-Z]+)([A-Z][a-z])/g, '$1 $2')
    .split(/[\s_.-]+/)
    .filter((w) => w !== '');
}

/** The words of `name` that start, case-insensitively, with a forbidden token. */
function forbiddenWords(name: string): string[] {
  return wordsOf(name).filter((w) => FORBIDDEN_TOKENS.some((t) => w.toLowerCase().startsWith(t)));
}

const DECLARED_EXPORT = /\bexport\s+(?:declare\s+)?(?:interface|type|class|function|const|let|async\s+function)\s+([A-Za-z_$][\w$]*)/g;
const LIST_EXPORT = /\bexport\s+(?:type\s+)?\{([^}]*)\}/g;

/** Every exported name of a module's text: the declared ones and every name inside `export { ... }`. */
function exportedNames(text: string): string[] {
  const names: string[] = [];
  for (const match of text.matchAll(DECLARED_EXPORT)) names.push(match[1] ?? '');
  for (const match of text.matchAll(LIST_EXPORT)) {
    for (const word of (match[1] ?? '').split(/[\s,]+/)) {
      if (word !== '' && word !== 'as' && word !== 'type') names.push(word);
    }
  }
  return names;
}

describe('SC-013 names', () => {
  it('no forbidden word in src', () => {
    const hits: string[] = [];
    let nameCount = 0;
    for (const file of srcTsFiles()) {
      for (const name of exportedNames(stripComments(fs.readFileSync(file, 'utf8')))) {
        nameCount += 1;
        if (forbiddenWords(name).length > 0) hits.push(`${relative(file)}: export ${name}`);
      }
    }
    const entries = [...listDirectories(SRC_DIR), ...srcTsFiles()];
    for (const entry of entries) {
      if (forbiddenWords(path.basename(entry)).length > 0) hits.push(`path ${relative(entry)}`);
    }
    expect(nameCount).toBeGreaterThan(0);
    expect(entries.length).toBeGreaterThan(FR007_DIRECTORIES.length);
    expect(hits).toEqual([]);
  });

  it('no forbidden directory', () => {
    const forbidden: readonly string[] = FORBIDDEN_DIRECTORIES;
    const hits = listDirectories(PACKAGE_DIR)
      .filter((dir) => forbidden.includes(path.basename(dir).toLowerCase()))
      .map(relative);
    expect(hits).toEqual([]);

    const srcDirectories = fs
      .readdirSync(SRC_DIR, { withFileTypes: true })
      .filter((entry) => entry.isDirectory())
      .map((entry) => entry.name)
      .sort();
    expect(srcDirectories).toEqual([...FR007_DIRECTORIES]);
  });

  it("the word rule's own cases", () => {
    expect(forbiddenWords('Tts' + 'Provider')).toEqual(['Tts']);
    expect(forbiddenWords('approved' + 'Plan')).toEqual(['approved']);
    expect(forbiddenWords('mcp' + '-server')).toEqual(['mcp']);
    expect(forbiddenWords('LLM' + 'Planner')).toEqual(['LLM', 'Planner']);
    expect(forbiddenWords('doc_' + 'ingester.ts')).toEqual(['ingester']);
    expect(forbiddenWords('fullMatch')).toEqual([]);
    expect(forbiddenWords('ARTIFACT_KINDS')).toEqual([]);
    expect(exportedNames('export interface A {}\nexport async function b() {}\nexport { c, d as e } from "./x.ts";\nexport type { F } from "./y.ts";')).toEqual(['A', 'b', 'c', 'd', 'e', 'F']);
  });
});

// ---- SC-024 no process start in src (FR-063) ------------------------------------------------------------------------

/** An import, dynamic import or require of `module` (a regular expression source). */
function importOf(module: string): RegExp {
  return new RegExp(
    String.raw`(?:\bfrom\s*|\bimport\s*|\bimport\s*\(\s*|\brequire\s*\(\s*)(['"\x60])` + module + String.raw`\1`,
  );
}

const PROCESS_IMPORT = importOf(String.raw`(?:node:)?(?:child_process|worker_threads)`);
const WORKER_IMPORT = importOf(String.raw`(?:node:)?worker_threads`);

function startsProcesses(text: string): boolean {
  return PROCESS_IMPORT.test(stripComments(text));
}

/** The three files outside `host/` that may start a process. */
const PROCESS_FILES: readonly string[] = ['capture/seams.ts', 'narration/decode.ts', 'assembly/ffmpeg.ts'];

/**
 * The SC-024 scan of one file, `srcPath` relative to src/ with `/` separators (FR-137): `child_process` is allowed
 * under `host/`, in exactly one capture file, `capture/seams.ts` (specs/krate-demo-phase9/plan.md PD11, decision D-2),
 * in exactly one narration file, `narration/decode.ts` (specs/krate-demo-phase14/plan.md section 3.8), and in exactly
 * one assembly file, `assembly/ffmpeg.ts` (specs/krate-demo-phase15/plan.md section 3.9); `worker_threads` nowhere.
 */
function startsProcessesAt(srcPath: string, text: string): boolean {
  if (srcPath.startsWith('host/') || PROCESS_FILES.includes(srcPath)) return WORKER_IMPORT.test(stripComments(text));
  return startsProcesses(text);
}

const NETWORK_IMPORT = importOf(String.raw`(?:node:)?(?:net|http|https|dgram)`);

/**
 * The SC-014 network scan of one file, `srcPath` relative to src/ with `/` separators (specs/krate-demo-phase10 FR-030):
 * a file under `engine/` imports, dynamically imports or requires no `net`, `http`, `https` or `dgram` module. The rest
 * of src/ is covered by tools/lint-demo-no-ai.js.
 */
function startsNetworkAt(srcPath: string, text: string): boolean {
  return srcPath.startsWith('engine/') && NETWORK_IMPORT.test(stripComments(text));
}

const PRESENTATION_CALL = /\bpresentation\s*\??\.\s*([A-Za-z_$][\w$]*)\s*\(/g;
const ALLOWED_PRESENTATION_CALLS: readonly string[] = ['openEditor', 'closeEditor', 'info'];
const PARAMETER_READ = /\bgetParameter\s*\(/g;

/**
 * FR-028: the calls of a module's text that would reach the plugin outside `HostAdapter`'s parameter path: a
 * `presentation.` member call other than `openEditor`, `closeEditor` or `info`, and any `getParameter(` (the engine
 * reads values only with `getParameterDisplay`).
 */
function secondParameterPaths(text: string): string[] {
  const code = stripComments(text);
  const hits: string[] = [];
  for (const match of code.matchAll(PRESENTATION_CALL)) {
    const member = match[1] ?? '';
    if (!ALLOWED_PRESENTATION_CALLS.includes(member)) hits.push(`presentation.${member}(`);
  }
  const reads = [...code.matchAll(PARAMETER_READ)].length;
  return [...hits, ...Array.from({ length: reads }, () => 'getParameter(')];
}

/** The two engine files that may call the plugin's Presentation API (specs/krate-demo-phase12/tasks.md correction 2). */
const PRESENTATION_API_FILES: readonly string[] = ['engine/presentation.ts', 'engine/run.ts'];
/**
 * A call of a member of `HostPresentationApi` (src/host/presentation-api.ts). `getSchema` counts only without an
 * argument: the API's takes none, and Ajv's method of the same name, which the engine calls too, always takes one.
 */
const PRESENTATION_API_CALL =
  /\.\s*(getState|getCapabilities|performAction|setState|waitForOperation|clearAllHighlights|resetState|getSchema(?=\s*\(\s*\)))\s*\(/g;

/**
 * The calls in an engine module's text that reach the plugin's Presentation API, from any file but the two above;
 * `segment.ts` only passes the object on.
 */
function presentationApiCallsAt(srcPath: string, text: string): string[] {
  if (PRESENTATION_API_FILES.includes(srcPath)) return [];
  return [...stripComments(text).matchAll(PRESENTATION_API_CALL)].map((match) => `.${match[1] ?? ''}(`);
}

function srcRelative(file: string): string {
  return path.relative(SRC_DIR, file).split(path.sep).join('/');
}

describe('SC-024 no process start in src', () => {
  it('no child_process or worker_threads import or require in any src module', () => {
    const files = srcTsFiles();
    expect(files.length).toBeGreaterThan(0);
    const hits = files.filter((file) => startsProcessesAt(srcRelative(file), fs.readFileSync(file, 'utf8'))).map(relative);
    expect(hits).toEqual([]);
  });

  it("the scan's own cases", () => {
    const child = 'child' + '_process';
    const worker = 'worker' + '_threads';
    expect(startsProcesses(`import { spawn } from 'node:${child}';`)).toBe(true);
    expect(startsProcesses(`import * as cp from "${child}";`)).toBe(true);
    expect(startsProcesses(`import '${worker}';`)).toBe(true);
    expect(startsProcesses(`const w = await import('node:${worker}');`)).toBe(true);
    expect(startsProcesses(`const cp = require("${child}");`)).toBe(true);
    expect(startsProcesses(`// import { spawn } from 'node:${child}';`)).toBe(false);
    expect(startsProcesses(`const note = 'no ${child} here';`)).toBe(false);
  });

  // FR-137 (specs/krate-demo-phase5/spec.md; FR-110): src/host/ may start a process, and so may the capture
  // controller's production seams in src/capture/seams.ts alone (specs/krate-demo-phase9/plan.md PD11, D-2), the
  // voice decoder in src/narration/decode.ts alone (specs/krate-demo-phase14/plan.md section 3.8, FR-011) and the
  // assembly's src/assembly/ffmpeg.ts alone (specs/krate-demo-phase15/plan.md section 3.9).
  it('child_process is allowed only under src/host/ and in the capture, narration and assembly process files', () => {
    const spawnImport = `import { spawn } from 'node:${'child' + '_process'}';`;
    const workerImport = `import { Worker } from 'node:${'worker' + '_threads'}';`;
    expect(startsProcessesAt('host/launcher.ts', spawnImport)).toBe(false);
    expect(startsProcessesAt('project/x.ts', spawnImport)).toBe(true);
    expect(startsProcessesAt('host/launcher.ts', workerImport)).toBe(true);
    expect(startsProcessesAt('capture/seams.ts', spawnImport)).toBe(false);
    expect(startsProcessesAt('capture/controller.ts', spawnImport)).toBe(true);
    expect(startsProcessesAt('capture/ffmpeg-recorder.ts', spawnImport)).toBe(true);
    expect(startsProcessesAt('capture/win32-query.ts', spawnImport)).toBe(true);
    expect(startsProcessesAt('capture/seams.ts', workerImport)).toBe(true);
    expect(startsProcessesAt('narration/decode.ts', spawnImport)).toBe(false);
    expect(startsProcessesAt('narration/import.ts', spawnImport)).toBe(true);
    expect(startsProcessesAt('narration/decode.ts', workerImport)).toBe(true);
    expect(startsProcessesAt('assembly/ffmpeg.ts', spawnImport)).toBe(false);
    expect(startsProcessesAt('assembly/render.ts', spawnImport)).toBe(true);
    expect(startsProcessesAt('assembly/ffmpeg.ts', workerImport)).toBe(true);
  });
});

// ---- SC-014 third bullet, FR-030: no network module in the engine; FR-028: one parameter path ----------------------
// specs/krate-demo-phase10/spec.md FR-028, FR-030, SC-014; plan.md section 7 rows "SC-014" and "FR-028"; tasks.md T022.

const engineTsFiles = (): string[] => listFiles(path.join(SRC_DIR, 'engine'), (name) => name.endsWith('.ts'));

describe('SC-014 no network module in the engine', () => {
  it('src/engine/** imports no network module', () => {
    const files = engineTsFiles();
    expect(files.length).toBeGreaterThan(0);
    const hits = files.filter((file) => startsNetworkAt(srcRelative(file), fs.readFileSync(file, 'utf8'))).map(relative);
    expect(hits).toEqual([]);
  });

  it("the scan's own cases", () => {
    for (const name of ['net', 'http', 'https', 'dgram']) {
      const mod = 'node' + ':' + name;
      expect(startsNetworkAt('engine/run.ts', `import * as m from '${mod}';`)).toBe(true);
      expect(startsNetworkAt('engine/run.ts', `import { x } from "${name}";`)).toBe(true);
      expect(startsNetworkAt('engine/run.ts', `const m = await import('${mod}');`)).toBe(true);
      expect(startsNetworkAt('engine/run.ts', `const m = require("${mod}");`)).toBe(true);
      expect(startsNetworkAt('engine/run.ts', `const m = require('${name}');`)).toBe(true);
      expect(startsNetworkAt('engine/run.ts', `// import * as m from '${mod}';`)).toBe(false);
      expect(startsNetworkAt('engine/run.ts', `/* const m = require('${mod}'); */`)).toBe(false);
      expect(startsNetworkAt('engine/run.ts', `const note = 'no ${mod} here';`)).toBe(false);
    }
    expect(startsNetworkAt('engine/run.ts', "import * as fs from 'node:fs';")).toBe(false);
    expect(startsNetworkAt('engine/run.ts', "import { x } from './network.ts';")).toBe(false);
  });
});

describe('FR-028 one parameter path', () => {
  it('engine sets parameters only through the adapter', () => {
    const files = engineTsFiles();
    expect(files.length).toBeGreaterThan(0);
    const hits: string[] = [];
    for (const file of files) {
      for (const hit of secondParameterPaths(fs.readFileSync(file, 'utf8'))) hits.push(`${relative(file)}: ${hit}`);
    }
    expect(hits).toEqual([]);
  });

  it("the scan's own cases", () => {
    const pres = 'presentation';
    const read = 'getParameter';
    expect(secondParameterPaths(`await host.${pres}.openEditor('t');`)).toEqual([]);
    expect(secondParameterPaths(`await host.${pres}.closeEditor();`)).toEqual([]);
    expect(secondParameterPaths(`const i = await port.${pres}?.info();`)).toEqual([]);
    expect(secondParameterPaths(`await host.${pres}.setContentScale(2);`)).toEqual([`${pres}.setContentScale(`]);
    expect(secondParameterPaths(`await host.${pres} . focus ();`)).toEqual([`${pres}.focus(`]);
    expect(secondParameterPaths(`const a = c.${pres}.action;`)).toEqual([]);
    expect(secondParameterPaths(`const v = await host.${read}('p');`)).toEqual([`${read}(`]);
    expect(secondParameterPaths(`const d = await host.${read}Display('p');`)).toEqual([]);
    expect(secondParameterPaths(`// await host.${pres}.setSize(1, 2); host.${read}('p');`)).toEqual([]);
  });
});

describe('krate-demo-phase12: one way to the Presentation API in the engine', () => {
  it('only presentation.ts and run.ts call a member of HostPresentationApi', () => {
    const hits: string[] = [];
    for (const file of engineTsFiles()) {
      const srcPath = srcRelative(file);
      for (const hit of presentationApiCallsAt(srcPath, fs.readFileSync(file, 'utf8'))) hits.push(`${srcPath}: ${hit}`);
    }
    expect(hits).toEqual([]);
    for (const allowed of PRESENTATION_API_FILES) expect(fs.existsSync(path.join(SRC_DIR, allowed)), allowed).toBe(true);
  });

  it.each([
    ['getSchema', ''], ['getState', "['a']"], ['getCapabilities', ''], ['performAction', 'request'], ['setState', 'request'],
    ['waitForOperation', '1, 300'], ['clearAllHighlights', ''], ['resetState', ''],
  ])('a planted call of %s is found', (member, args) => {
    const segment = fs.readFileSync(path.join(SRC_DIR, 'engine', 'segment.ts'), 'utf8');
    const planted = (call: string): string => `${segment}\nexport const planted = async () => { await ${call}; };\n`;
    const call = `io.api.${member}(${args})`;
    expect(presentationApiCallsAt('engine/segment.ts', planted(call))).toEqual([`.${member}(`]);
    expect(presentationApiCallsAt('engine/cleanup.ts', planted(`api\n  ?.${member} (${args})`))).toEqual([`.${member}(`]);
    expect(presentationApiCallsAt('engine/presentation.ts', planted(call))).toEqual([]);
    expect(presentationApiCallsAt('engine/run.ts', planted(call))).toEqual([]);
    expect(presentationApiCallsAt('engine/segment.ts', `${segment}\n// await ${call};\n`)).toEqual([]);
  });

  it('passing the object on, and the schema lookup of Ajv, are no calls of it', () => {
    expect(presentationApiCallsAt('engine/segment.ts', 'await runInitialSteps({ api: host.presentationApi }, seg);')).toEqual([]);
    expect(presentationApiCallsAt('engine/segment.ts', 'const validate = executionAjv().getSchema(id);')).toEqual([]);
  });
});

// ---- Phase 23, PD19: the list of needed areas is no command's ---------------------------------------------------------

/** Whether a module's text names the engine's seam `neededAreas` (specs/krate-demo-phase23/plan.md section 3.6). */
const namesNeededAreas = (text: string): boolean => /\bneededAreas\b/.test(stripComments(text));

describe('krate-demo-phase23: no command gives the needed areas (PD19)', () => {
  it('no file under src/cli/ names the seam neededAreas', () => {
    const files = listFiles(path.join(SRC_DIR, 'cli'), (name) => name.endsWith('.ts'));
    expect(files.map(srcRelative)).toContain('cli/run-command.ts');
    expect(files.filter((file) => namesNeededAreas(fs.readFileSync(file, 'utf8'))).map(relative)).toEqual([]);
    expect(namesNeededAreas(fs.readFileSync(path.join(SRC_DIR, 'engine', 'index.ts'), 'utf8'))).toBe(true);
  });

  it('a planted line is found', () => {
    const command = fs.readFileSync(path.join(SRC_DIR, 'cli', 'run-command.ts'), 'utf8');
    for (const line of [
      'const engine = createExecutionEngine({ neededAreas: () => [] });', "deps['neededAreas'] = list;", 'const { neededAreas } = deps;',
    ]) {
      expect(namesNeededAreas(`${command}\n${line}\n`), line).toBe(true);
    }
    expect(namesNeededAreas(`${command}\n// neededAreas: () => []\n`)).toBe(false);
  });
});

// ---- DS17 only gate.ts issues a ValidatedDemo (specs/krate-demo-phase7 FR-050, plan 3.14) ---------------------------

const VALUE_EXPORT = /\bexport\s+(?:declare\s+)?(?:default\s+)?(?:async\s+)?(?:function\*?|const|let|var|class|enum)\s+([A-Za-z_$][\w$]*)/g;
const VALUE_LIST_EXPORT = /\bexport\s+\{([^}]*)\}/g;

/** The value (runtime) exports of a module's text: declared functions, variables, classes, enums and `export { }`
 *  names without `type`; `export type { }`, interfaces and type aliases are erased. */
function valueExports(text: string): string[] {
  const names: string[] = [];
  for (const match of text.matchAll(VALUE_EXPORT)) names.push(match[1] ?? '');
  for (const match of text.matchAll(VALUE_LIST_EXPORT)) {
    for (const item of (match[1] ?? '').split(',')) {
      const words = item.trim().split(/\s+/).filter((w) => w !== '');
      if (words.length === 0 || words[0] === 'type') continue;
      names.push(words[words.length - 1] ?? '');
    }
  }
  return names.sort();
}

describe('DS17 only gate.ts issues a ValidatedDemo', () => {
  it('DS17 only gate.ts issues a ValidatedDemo', () => {
    const gateFile = path.join(SRC_DIR, 'validator', 'gate.ts');
    const gate = stripComments(fs.readFileSync(gateFile, 'utf8'));
    expect(gate).toContain('WeakSet');
    expect(exportedNames(gate)).not.toContain('issued');
    expect(valueExports(gate)).toEqual(['isIssued', 'validateDemo']);

    const others = srcTsFiles()
      .filter((file) => file !== gateFile)
      .filter((file) => {
        const text = stripComments(fs.readFileSync(file, 'utf8'));
        return text.includes('WeakSet') && text.includes('ValidatedDemo');
      })
      .map(relative);
    expect(others).toEqual([]);
  });

  it("the value-export scan's own cases", () => {
    expect(valueExports('export function a() {}\nexport const b = 1;\nexport interface C {}\nexport type D = 1;')).toEqual(['a', 'b']);
    expect(valueExports('export { e, f as g } from "./x.ts";\nexport type { H } from "./y.ts";\nexport { type I, j };')).toEqual(['e', 'g', 'j']);
    expect(valueExports('export async function k() {}\nexport class L {}')).toEqual(['L', 'k']);
  });
});

// ---- SC-014 none skipped (local cover of FR-086) --------------------------------------------------------------------

const SKIP_MARKER = new RegExp(String.raw`\.(?:skip|only|todo|skipIf|runIf)\(|\{\s*(?:skip|todo)\s*:`);

function skipMarkers(text: string): string[] {
  return stripComments(text)
    .split('\n')
    .filter((line) => SKIP_MARKER.test(line))
    .map((line) => line.trim());
}

describe('no skipped, focused or todo test', () => {
  it('finds none in tests and contracts/project', () => {
    const files = [
      ...listFiles(path.join(PACKAGE_DIR, 'tests'), (name) => name.endsWith('.ts')),
      ...listFiles(path.join(PACKAGE_DIR, 'contracts', 'project'), (name) => name.endsWith('.test.mjs')).filter(
        (file) => path.dirname(file) === path.join(PACKAGE_DIR, 'contracts', 'project'),
      ),
    ];
    expect(files.length).toBeGreaterThan(0);
    const hits: string[] = [];
    for (const file of files) {
      for (const line of skipMarkers(fs.readFileSync(file, 'utf8'))) hits.push(`${relative(file)}: ${line}`);
    }
    expect(hits).toEqual([]);
  });

  it("the scan's own cases", () => {
    const itSkip = 'it.' + 'skip(';
    expect(skipMarkers(itSkip + "'x', () => {});")).toHaveLength(1);
    expect(skipMarkers("test('x', { " + 'skip: true }, () => {});')).toHaveLength(1);
    expect(skipMarkers('describe.' + "only('x', () => {});")).toHaveLength(1);
    expect(skipMarkers('it.' + "todo('x');")).toHaveLength(1);
    expect(skipMarkers('it.' + "skipIf(true)('x', () => {});")).toHaveLength(1);
    expect(skipMarkers('// ' + itSkip + "'x', () => {});")).toEqual([]);
    expect(skipMarkers("it('x', () => {});")).toEqual([]);
  });
});
