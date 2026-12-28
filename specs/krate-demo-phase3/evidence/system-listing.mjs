// SC-001 evidence (specs/krate-demo-phase3 tasks.md T001, plan §6 "Never the user's setup"): a recursive listing of
// every system location a build or a gate could write into, taken before the phase's first build, after it and after
// the gates; the three listings must be identical.
//   node system-listing.mjs --out <file>        writes the listing of launch-env.mjs protectedRoots (the four SC-001
//                                              locations plus %CommonProgramFiles(x86)%\VST3 and Documents\Krate Audio)
//   node system-listing.mjs --compare <a> <b>  prints `identical` (exit 0), or each differing path (exit 1)
// Reads no stdin, writes only the --out file. Node built-ins and launch-env.mjs only.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const launchEnv = path.resolve(here, '..', '..', '..', 'apps', 'krate-demo', 'probes', 'driver', 'launch-env.mjs');
const { protectedRoots, listRoots, compareListings } = await import(pathToFileURL(launchEnv).href);

const FORMAT = 'krate-demo-phase3-system-listing';
const VERSION = 1;

function usage(message) {
  process.stderr.write(`system-listing: ${message}\nusage: system-listing.mjs --out <file> | --compare <a.json> <b.json>\n`);
  process.exit(2);
}

function readListing(file) {
  const doc = JSON.parse(fs.readFileSync(file, 'utf8'));
  if (doc.format !== FORMAT || doc.version !== VERSION) {
    throw new Error(`${file}: not a ${FORMAT} version ${VERSION} document`);
  }
  return doc.roots;
}

// Every path (root-qualified) whose entry differs between the two listings of one root list.
function differingPaths(before, after) {
  const out = [];
  before.forEach((b, i) => {
    const a = after[i];
    const at = (p) => (p ? `${b.root}/${p}` : b.root);
    if (b.absent !== a.absent) out.push(at(''));
    const bDirs = new Set(b.dirs);
    const aDirs = new Set(a.dirs);
    for (const d of new Set([...b.dirs, ...a.dirs])) if (bDirs.has(d) !== aDirs.has(d)) out.push(at(d));
    const bFiles = new Map(b.files.map((f) => [f.path, f]));
    const aFiles = new Map(a.files.map((f) => [f.path, f]));
    for (const p of new Set([...bFiles.keys(), ...aFiles.keys()])) {
      const x = bFiles.get(p);
      const y = aFiles.get(p);
      if (!x || !y || x.size !== y.size || x.mtimeMs !== y.mtimeMs || x.sha256 !== y.sha256) out.push(at(p));
    }
  });
  return out;
}

const args = process.argv.slice(2);
if (args[0] === '--out' && args.length === 2) {
  const roots = protectedRoots(process.env);
  const doc = { format: FORMAT, version: VERSION, takenAt: new Date().toISOString(), roots: listRoots(roots) };
  fs.mkdirSync(path.dirname(path.resolve(args[1])), { recursive: true });
  fs.writeFileSync(args[1], `${JSON.stringify(doc, null, 2)}\n`);
  for (const r of doc.roots) {
    process.stdout.write(`${r.root}: ${r.absent ? 'absent' : `${r.dirs.length} dirs, ${r.files.length} files`}\n`);
  }
} else if (args[0] === '--compare' && args.length === 3) {
  const before = readListing(args[1]);
  const after = readListing(args[2]);
  // No process list: a change is never explained by a loaded plugin here, so the verdict is identical or changed.
  if (compareListings(before, after, []) === 'identical') {
    process.stdout.write('identical\n');
  } else {
    for (const p of differingPaths(before, after)) process.stdout.write(`${p}\n`);
    process.exitCode = 1;
  }
} else {
  usage('expected --out <file> or --compare <a.json> <b.json>');
}
