// Shared helpers of the Krate Demo Phase 3 evidence scripts (specs/krate-demo-phase3 tasks.md T016, plan §3.13 first
// paragraph, FR-107). Exports only, no CLI. Node built-ins only, plus Ajv from apps/krate-demo/contracts/node_modules
// (Phase 2's pinned copy, loaded on demand by ajvForSchemasInTree). Reads no stdin, asks nothing, opens no socket.
import { spawnSync } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import { createRequire } from 'node:module';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');

// FR-107 / plan §3.13: a running build, gate, clang-tidy, spike or test executable makes the machine busy.
const BUSY_IMAGES = ['cmake.exe', 'msbuild.exe', 'cl.exe', 'clang-tidy.exe', 'krate_demo_host_spike.exe'];
const GATE_SCRIPT = 'run-gate.js';

function run(argv, timeoutMs = 60000) {
  return spawnSync(argv[0], argv.slice(1), { encoding: 'utf8', windowsHide: true, timeout: timeoutMs, maxBuffer: 64 << 20 });
}

// One CSV line of `tasklist /fo csv` (every field quoted, a quote inside a field doubled).
function parseCsvLine(line) {
  const fields = [];
  const re = /"((?:[^"]|"")*)"/g;
  let m;
  while ((m = re.exec(line)) !== null) fields.push(m[1].replace(/""/g, '"'));
  return fields;
}

// The first busy process as "<image> (pid N)[: <detail>]", or null. Throws when the process list or the node command
// lines cannot be read: an unreadable list never counts as an idle machine.
export function busyMachine() {
  const list = run(['tasklist', '/fo', 'csv', '/v', '/nh'], 180000);   // /v (window titles) measured 32 s here
  if (list.error || list.status !== 0) throw new Error('tasklist missing');
  const nodePids = [];
  for (const line of list.stdout.split(/\r?\n/)) {
    const f = parseCsvLine(line);
    if (f.length < 2) continue;
    const image = f[0];
    const pid = Number(f[1]);
    const lower = image.toLowerCase();
    if (BUSY_IMAGES.includes(lower) || /_tests\.exe$/.test(lower)) return `${image} (pid ${pid})`;
    if (lower === 'node.exe' && pid !== process.pid) {
      const windowTitle = f[f.length - 1] ?? '';
      if (windowTitle.includes(GATE_SCRIPT)) return `${image} (pid ${pid}): window "${windowTitle}"`;
      nodePids.push(pid);
    }
  }
  if (nodePids.length === 0) return null;
  // Command lines: wmic is not assumed (plan §3.13); Get-CimInstance through pwsh.
  const query = "Get-CimInstance Win32_Process -Filter \"Name='node.exe'\" | ForEach-Object { \"$($_.ProcessId)`t$($_.CommandLine)\" }";
  const cim = run(['pwsh', '-NoProfile', '-NonInteractive', '-Command', query]);
  if (cim.error || cim.status !== 0) throw new Error('pwsh missing');
  for (const line of cim.stdout.split(/\r?\n/)) {
    const tab = line.indexOf('\t');
    if (tab < 0) continue;
    const pid = Number(line.slice(0, tab));
    const commandLine = line.slice(tab + 1);
    if (pid !== process.pid && commandLine.includes(GATE_SCRIPT)) return `node.exe (pid ${pid}): ${commandLine.trim()}`;
  }
  return null;
}

// Runs a tool (no shell) and returns its output (stdout, then stderr) only when it exits 0 and a line of that output
// starts with linePrefix; otherwise throws Error('<label> missing'). The printed line is the test, not the exit code
// alone (plan §3.13: a tool may answer an unknown option with a message and still exit 0).
export function requireTool(label, argv, linePrefix) {
  const r = run(argv);
  if (r.error || r.status !== 0) throw new Error(`${label} missing`);
  const output = `${r.stdout ?? ''}${r.stderr ?? ''}`;
  if (!output.split(/\r?\n/).some((line) => line.startsWith(linePrefix))) throw new Error(`${label} missing`);
  return output;
}

// SHA-256 (hex) of the bytes on disk, line endings kept as they are.
export function sha256File(file) {
  return crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
}

export function writeJson(file, obj) {
  fs.mkdirSync(path.dirname(path.resolve(file)), { recursive: true });
  fs.writeFileSync(file, `${JSON.stringify(obj, null, 2)}\n`);
}

// Ajv (2020-12 dialect, Phase 2's pinned copy in apps/krate-demo/contracts/node_modules) holding every
// apps/krate-demo/contracts/presentation/*.schema.json under the $id it declares. Whatever version the tree holds (v0
// or v1), every $id must be <prefix><file stem>; the prefix is returned so a caller can print which set it used.
//   validator(stem, def?) returns the compiled validate function of the schema, or of its $defs/<def>.
export function ajvForSchemasInTree(root = REPO_ROOT) {
  const contractsDir = path.join(root, 'apps', 'krate-demo', 'contracts');
  const ajvPkgFile = path.join(contractsDir, 'node_modules', 'ajv', 'package.json');
  if (!fs.existsSync(ajvPkgFile)) throw new Error('ajv missing (run npm ci --prefix apps/krate-demo/contracts)');
  const pinned = JSON.parse(fs.readFileSync(path.join(contractsDir, 'package.json'), 'utf8')).devDependencies?.ajv;
  const installed = JSON.parse(fs.readFileSync(ajvPkgFile, 'utf8')).version;
  if (installed !== pinned) throw new Error(`ajv ${installed} installed, ${pinned} pinned`);
  const ajvModule = createRequire(ajvPkgFile)('./dist/2020');
  const Ajv2020 = ajvModule.default ?? ajvModule;
  const ajv = new Ajv2020({ strict: true, allErrors: true });

  const schemaDir = path.join(contractsDir, 'presentation');
  const files = fs.readdirSync(schemaDir).filter((f) => f.endsWith('.schema.json')).sort();
  if (files.length === 0) throw new Error(`no *.schema.json in ${schemaDir}`);
  const ids = {};
  let idPrefix = null;
  for (const f of files) {
    const stem = f.slice(0, -'.schema.json'.length);
    const schema = JSON.parse(fs.readFileSync(path.join(schemaDir, f), 'utf8'));
    const id = schema.$id;
    if (typeof id !== 'string' || !id.endsWith(`:${stem}`)) throw new Error(`${f}: $id ${id} does not end with :${stem}`);
    const prefix = id.slice(0, id.length - stem.length);
    if (idPrefix === null) idPrefix = prefix;
    else if (prefix !== idPrefix) throw new Error(`${f}: $id prefix ${prefix} differs from ${idPrefix}`);
    ids[stem] = id;
    ajv.addSchema(schema);
  }
  const validator = (stem, def) => {
    if (!Object.hasOwn(ids, stem)) throw new Error(`no schema file with stem ${stem}`);
    const ref = def ? `${ids[stem]}#/$defs/${def}` : ids[stem];
    const validate = ajv.getSchema(ref);
    if (!validate) throw new Error(`Ajv has no schema ${ref}`);
    return validate;
  };
  return { ajv, ids, idPrefix, validator };
}

// kApiVersion{M, m} as presentation_contract.h defines it, as { major, minor }.
export function readApiVersionFromHeader(root = REPO_ROOT) {
  const header = path.join(root, 'plugins', 'shared', 'src', 'presentation', 'presentation_contract.h');
  const text = fs.readFileSync(header, 'utf8');
  // Positional {1, 0} or designated {.major = 1, .minor = 0} (the form clang-tidy's modernize-use-designated-initializers wants).
  const all = [...text.matchAll(/\bconstexpr\s+ApiVersion\s+kApiVersion\s*\{\s*(?:\.major\s*=\s*)?(\d+)\s*,\s*(?:\.minor\s*=\s*)?(\d+)\s*\}/g)];
  if (all.length !== 1) throw new Error(`${header}: expected one kApiVersion{M, m} definition, found ${all.length}`);
  return { major: Number(all[0][1]), minor: Number(all[0][2]) };
}
