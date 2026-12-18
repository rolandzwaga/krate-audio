// lane-u8-review.mjs -- lane U8: the user's review of the Profundum examples (specs/krate-demo-phase8 tasks.md T042; plan
// section 10 row U8, binding; spec SC-015, FR-033, FR-059 and "Lanes that need the user or the main loop", lane U8). Its
// pass rule is checkLaneU8Judgement (lane-common.mjs, PD12; self-tested by lane-t8-trial.mjs --self-test, SC-028). The
// user runs it; never an agent. Reads no stdin, asks nothing, opens no socket.
//
// Usage:
//   node specs/krate-demo-phase8/evidence/lane-u8-review.mjs           writes records/lane-u8/judgement.md
//   node specs/krate-demo-phase8/evidence/lane-u8-review.mjs --check   the pass rule (SC-015)
//
// Precondition (both forms): node specs/krate-demo-phase8/evidence/lane-p8-pack.mjs --check exits 0 (lane P8 passed
// and its recorded FORMAT.md, AUTHORING.md and example hashes equal the committed files'), else exit 2 "run lane P8
// first" with nothing written.
//
// Without --check: writes records/lane-u8/judgement.md holding the SHA-256 of apps/krate-demo/authoring/AUTHORING.md and
// FORMAT.md (exact bytes), lane P8's HEAD, and one section per example of apps/krate-demo/authoring/examples/profundum/
// with its version-neutral SHA-256 (FR-059: pluginVersion ignored) and an empty `Verdict: `. The user reads each example
// beside plugins/profundum/MANUAL.md and writes `accepted` or the corrections wanted. Corrections go into the examples,
// then lane P8 runs again and this review restarts. An existing judgement with any verdict filled is never overwritten
// (exit 2 naming it: move it aside to restart); one whose verdicts are all empty is written afresh.
//
// With --check: checkLaneU8Judgement(judgement, <the example directory listing as repository paths>, committedBytes):
// exits 0 only when every example has a section, every `Verdict:` reads exactly `accepted`, every recorded
// version-neutral hash equals the committed example's and the recorded AUTHORING.md and FORMAT.md SHA-256 equal the
// committed files' (git cat-file --filters HEAD:<path>, lane U6's form). An empty or corrections verdict fails it, so
// lane T8 cannot start on examples the user has not accepted.
//
// Safety (plan section 6): loads no plugin, starts no host, builds nothing; writes only its judgement file. Spawns only
// node (lane P8's --check) and git (through committedBytes).
//
// Exit codes: 0 judgement written / check passed; 1 check failed (each reason printed); 2 usage or a failed
// precondition (nothing written), a filled judgement in the way, or, with --check, no judgement.

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { checkLaneU8Judgement, committedBytes, RECORDS_DIR, REPO_ROOT, sha256File, versionNeutralHash } from './lane-common.mjs';

const PLUGIN = 'profundum';
const AUTHORING_DIR = 'apps/krate-demo/authoring';
const EXAMPLES_DIR = `${AUTHORING_DIR}/examples/${PLUGIN}`;
const MANUAL = `plugins/${PLUGIN}/MANUAL.md`;
const P8_SCRIPT = 'specs/krate-demo-phase8/evidence/lane-p8-pack.mjs';
const P8_RESULT = `${RECORDS_DIR}/lane-p8/result.json`;
const JUDGEMENT = `${RECORDS_DIR}/lane-u8/judgement.md`;

const USAGE = 'usage: node specs/krate-demo-phase8/evidence/lane-u8-review.mjs [--check]';

const abs = (p) => path.resolve(REPO_ROOT, p);

/** The examples as repository paths (the regular files of EXAMPLES_DIR, ordinal order); [] when it is missing. */
function examplePaths() {
  const dir = abs(EXAMPLES_DIR);
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir, { withFileTypes: true }).filter((e) => e.isFile()).map((e) => `${EXAMPLES_DIR}/${e.name}`).sort();
}

/** Lane P8's --check; throws "run lane P8 first (...)" unless it exits 0. Returns P8's result.json. */
function requireLaneP8() {
  const r = spawnSync(process.execPath, [abs(P8_SCRIPT), '--check'], {
    cwd: REPO_ROOT, encoding: 'utf8', windowsHide: true, maxBuffer: 64 << 20,
  });
  if (r.error || r.status !== 0) {
    const last = `${r.stdout ?? ''}`.split(/\r?\n/).filter((l) => l.trim() !== '').pop() ?? (r.error ? r.error.message : '');
    throw new Error(`run lane P8 first (${P8_SCRIPT} --check exits ${String(r.status)}: ${last})`);
  }
  return JSON.parse(fs.readFileSync(abs(P8_RESULT), 'utf8'));
}

function writeJudgement(p8, examples) {
  const lines = [
    '# Lane U8: Profundum example review (SC-015)',
    '',
    `AUTHORING.md SHA-256: ${sha256File(`${AUTHORING_DIR}/AUTHORING.md`)}`,
    `FORMAT.md SHA-256: ${sha256File(`${AUTHORING_DIR}/FORMAT.md`)}`,
    `Lane P8 HEAD: ${p8.head ?? 'unknown'}`,
    '',
    `- Examples: \`${EXAMPLES_DIR}/\`, each read beside \`${MANUAL}\`, \`${AUTHORING_DIR}/AUTHORING.md\` and`,
    `  \`${AUTHORING_DIR}/FORMAT.md\`.`,
    `- Lane P8 record: \`${P8_RESULT}\` (${p8.lastLine ?? 'passed'}).`,
    `- Written: ${new Date().toISOString()} by \`node specs/krate-demo-phase8/evidence/lane-u8-review.mjs\`.`,
    '',
    'Fill each `Verdict: ` with `accepted`, or with the corrections wanted. Corrections go into the examples; lane P8',
    'then runs again and this review restarts. The pass rule:',
    '`node specs/krate-demo-phase8/evidence/lane-u8-review.mjs --check` (every verdict `accepted`; every example\'s',
    'version-neutral SHA-256, pluginVersion ignored, and the two exact SHA-256 above equal the committed files\').',
    '',
  ];
  for (const { file, hash } of examples) {
    lines.push(`## Example ${file}`, '', `Version-neutral SHA-256: ${hash}`, '', 'Verdict: ', '');
  }
  fs.mkdirSync(path.dirname(abs(JUDGEMENT)), { recursive: true });
  fs.writeFileSync(abs(JUDGEMENT), lines.join('\n'));
}

function main(argv) {
  const checkMode = argv.length === 1 && argv[0] === '--check';
  if (!(argv.length === 0 || checkMode)) {
    process.stderr.write(`lane-u8-review: unexpected argument "${argv[0]}"\n${USAGE}\n`);
    return 2;
  }

  let p8;
  try {
    p8 = requireLaneP8();
  } catch (err) {
    console.log(`lane-u8-review: refused: ${err instanceof Error ? err.message : String(err)}`);
    return 2;
  }

  const existing = fs.existsSync(abs(JUDGEMENT)) ? fs.readFileSync(abs(JUDGEMENT), 'utf8') : null;
  const files = examplePaths();

  if (!checkMode) {
    if (existing !== null && /^Verdict:[ \t]*\S/m.test(existing)) {
      console.log(`lane-u8-review: refused: ${JUDGEMENT} has filled verdicts; it is never overwritten (move it aside to restart the review)`);
      return 2;
    }
    if (files.length === 0) {
      console.log(`lane-u8-review: refused: no example in ${EXAMPLES_DIR}`);
      return 2;
    }
    const examples = files.map((file) => ({ file, hash: versionNeutralHash(fs.readFileSync(abs(file))) }));
    const notJson = examples.filter((e) => e.hash === null).map((e) => e.file);
    if (notJson.length > 0) {
      console.log(`lane-u8-review: refused: not JSON: ${notJson.join(', ')}`);
      return 2;
    }
    writeJudgement(p8, examples);
    console.log(`lane-u8-review: wrote ${JUDGEMENT} (${examples.length} examples): fill each Verdict, then run --check`);
    return 0;
  }

  // ---- --check -----------------------------------------------------------------------------------------------------
  if (existing === null) {
    console.log(`lane-u8-review: refused: ${JUDGEMENT} missing (run node specs/krate-demo-phase8/evidence/lane-u8-review.mjs first)`);
    return 2;
  }
  const problems = checkLaneU8Judgement(existing, files, committedBytes);
  for (const p of problems) console.log(`FAIL ${p}`);
  if (problems.length > 0) {
    console.log(`lane-u8-review: FAIL ${problems.length} problems`);
    return 1;
  }
  console.log(`lane-u8-review: PASS (${files.length} examples accepted; their version-neutral SHA-256 and the AUTHORING.md and FORMAT.md SHA-256 equal the committed files')`);
  return 0;
}

process.exitCode = main(process.argv.slice(2));
