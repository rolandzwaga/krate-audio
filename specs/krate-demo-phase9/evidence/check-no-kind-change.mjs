// check-no-kind-change.mjs -- SC-022's `git diff` clause, local only (specs/krate-demo-phase9 tasks.md T019; plan §8
// "SC-022's git diff clause", binding; spec SC-022, FR-066). Phase 9 adds no project kind: the diff from the phase base
// holds neither apps/krate-demo/src/project/kinds.ts nor a Phase 4 layout contract (apps/krate-demo/contracts/project/**).
// Never in CI: demo-ci.yml's checkout fetches one commit, so the phase base is absent there (plan §7.2 row
// capture-paths.test.ts). Node built-ins only; reads git and records/start.md, writes nothing, reads no stdin, opens no
// socket.
//
// CLI: node specs/krate-demo-phase9/evidence/check-no-kind-change.mjs        (no arguments)
//
// Steps: the phase base from specs/krate-demo-phase9/evidence/records/start.md (`Phase base: <hash>`, the regex of
// lane-common.mjs's phaseBase()); `git cat-file -e <base>^{commit}`; `git diff --name-only --no-renames <base>`.
// --no-renames is added to the plan's command so a kinds.ts renamed away is listed under its old name too, never hidden
// behind a rename pair.
//
// Exit codes: 0 no hit; 1 a hit (each named); 2 the cause named when start.md, its "Phase base:" line or the commit is
// missing, or git cannot answer (never a silent pass).
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
const START_RECORD = 'specs/krate-demo-phase9/evidence/records/start.md';
const KINDS = 'apps/krate-demo/src/project/kinds.ts';
const LAYOUT_CONTRACTS = 'apps/krate-demo/contracts/project/';
const NAME = 'check-no-kind-change';

function fail2(cause) {
  console.log(`${NAME}: cannot check: ${cause}`);
  process.exit(2);
}

function git(args) {
  return spawnSync('git', args, { cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20 });
}

if (process.argv.length > 2) {
  fail2(`unexpected argument "${process.argv[2]}" (usage: node specs/krate-demo-phase9/evidence/check-no-kind-change.mjs)`);
}

const startFile = path.resolve(REPO_ROOT, START_RECORD);
if (!fs.existsSync(startFile)) fail2(`${START_RECORD} missing (T001 writes the phase base there)`);
const m = /Phase base:\s*`?([0-9a-f]{7,40})`?/.exec(fs.readFileSync(startFile, 'utf8'));
if (!m) fail2(`${START_RECORD}: no "Phase base:" line`);
const base = m[1];

const exists = git(['cat-file', '-e', `${base}^{commit}`]);
if (exists.error) fail2(`git did not run (${exists.error.message})`);
if (exists.status !== 0) fail2(`the phase base ${base} is not a commit in this clone`);

const diff = git(['diff', '--name-only', '--no-renames', base]);
if (diff.error || diff.status !== 0) {
  fail2(`git diff --name-only --no-renames ${base} failed (${diff.error ? diff.error.message : (diff.stderr ?? '').trim()})`);
}
const changed = diff.stdout.split(/\r?\n/).map((l) => l.trim()).filter(Boolean);
const hits = changed.filter((p) => p === KINDS || p.startsWith(LAYOUT_CONTRACTS));

for (const h of hits) console.log(`HIT ${h}`);
if (hits.length > 0) {
  console.log(`${NAME}: FAIL ${hits.length} file(s) of the project kinds or the Phase 4 layout contract changed since ${base}`);
  process.exit(1);
}
console.log(`${NAME}: PASS no change to ${KINDS} or ${LAYOUT_CONTRACTS}** since ${base} (${changed.length} file(s) in the diff)`);
